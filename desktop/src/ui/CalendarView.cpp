#include "CalendarView.h"
#include "WorkspaceManager.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "../api/ApiClient.h"
#include "CalendarEntryDialog.h"
#include "LearningUi.h"
#include "TaskPriority.h"
#include "TaskLink.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimeZone>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace {

constexpr int hourHeight = 68;
constexpr int timeGutterWidth = 64;
constexpr int gridPadding = 12;
constexpr int entryMinimumHeight = 20;
constexpr int millisecondsPerHour = 3'600'000;
constexpr int daysPerWeek = 7;
constexpr int weekdayHeaderHeight = 28;

QDate mondayOf(const QDate date) {
    return date.addDays(1 - date.dayOfWeek());
}

bool occursOnDay(const CalendarEntry &entry, const QDateTime &start, const QDateTime &end) {
    return entry.startAt < end && (entry.endAt ? *entry.endAt > start : entry.startAt >= start);
}

QIcon calendarEntryIcon(const CalendarEntry &entry) {
    if (entry.isFlashcardSession) return Icons::get(Icons::Layers);
    if (entry.routineExecutionId) {
        const auto &key = entry.routineSystemTypeKey;
        if (key == "rss") return Icons::get(Icons::Rss);
        if (key == "ideas") return Icons::get(Icons::Thoughts);
        if (key == "learning") return Icons::get(Icons::Layers);
        if (key == "media") return Icons::get(Icons::Media);
        return Icons::get(Icons::Routine);
    }
    if (entry.systemTaskId) return Icons::get(Icons::Checklist);
    return Icons::get(entry.isReminder() ? Icons::Clock : Icons::Calendar);
}

class CalendarEntryButton final : public QAbstractButton {
public:
    CalendarEntryButton(ApiClient &apiClient, const CalendarEntry &entry, const Task *task,
                        const Context *context, const bool important, QWidget *parent)
        : QAbstractButton(parent),
          title(entry.name),
          startTime(entry.startAt.toLocalTime().toString("HH:mm")),
          time(startTime),
          nodeName(task ? task->domainNodeName : QString()),
          contextName(context ? context->title : QString()),
          contextImage(context ? contextIcon(context->icon) : QIcon()),
          typeIcon(calendarEntryIcon(entry)),
          fill(Theme::color(entry.isFlashcardSession ? "flashcardSessionSurface"
              : entry.routineExecutionId ? "calendarRoutineSurface"
              : entry.systemTaskId ? "calendarTaskSurface" : "calendarEntrySurface")),
          accent(context && context->color.isValid() ? context->color
              : Theme::color(entry.isFlashcardSession ? "flashcardSessionAccent"
                  : entry.isReminder() ? "calendarReminder"
                  : entry.routineExecutionId ? "calendarRoutineAccent" : "calendarEntryAccent")),
          important(important),
          showCompactRange((entry.isFlashcardSession || entry.routineExecutionId) && entry.endAt.has_value()),
          isFlashcardSession(entry.isFlashcardSession),
          taskIsTypeIcon(entry.systemTaskId.has_value() && !entry.routineExecutionId),
          taskAction(task ? new TaskLink(apiClient, *task, this) : nullptr),
          distinctTitle(task && task->name != entry.name),
          entryAction(task ? createLink(Icons::get(Icons::Calendar), "Kalendereintrag öffnen · " + title)
                           : nullptr),
          nodeAction(task && task->domainNodeId
                         ? createLink(Icons::get(Icons::Node), "Aufschrieb öffnen · " + nodeName)
                         : nullptr) {
        const auto dateFormat = "dd.MM.yyyy, HH:mm";
        QString details = germanUiLocale().toString(entry.startAt.toLocalTime(), dateFormat);
        if (entry.endAt) {
            time += " – " + entry.endAt->toLocalTime().toString("HH:mm");
            details += " – " + germanUiLocale().toString(entry.endAt->toLocalTime(), dateFormat);
        }
        if (important) {
            details += " · Hohe Priorität";
        }
        if (!nodeName.isEmpty()) {
            details += " · Aufschrieb: " + nodeName;
        }
        if (!contextName.isEmpty()) {
            details += " · Kontext: " + contextName;
        }
        if (entry.isLocked) {
            details += " · Gesperrt";
        }

        setAccessibleName(title);
        setAccessibleDescription(details);
        if (task || isFlashcardSession) {
            setToolTip(title + "\n" + details);
        } else if (showCompactRange) {
            setToolTip(title + "\n" + time);
        }
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setContextMenuPolicy(Qt::CustomContextMenu);
        if (entryAction) {
            connect(entryAction, &QToolButton::clicked, this, &QAbstractButton::click);
        }
    }

    QToolButton *nodeButton() const { return nodeAction; }

protected:
    void resizeEvent(QResizeEvent *) override {
        const QRect row = firstRow();
        int right = row.right() + 1;
        if (entryAction) {
            const int priorityWidth = important ? 9 : 0;
            const bool visible = row.width() >= iconWidth + taskAction->minimumSizeHint().width() + priorityWidth;
            if (visible) {
                right -= iconWidth;
                entryAction->setGeometry(iconRect(right, row));
            }
            entryAction->setVisible(visible);
        }
        if (nodeAction) {
            const bool visible = right - row.left() >= 2 * iconWidth + 26;
            nodeAction->setVisible(visible);
            nodeAction->setGeometry(iconRect(right - iconWidth, row));
        }
        if (taskAction) {
            QRect link = separateTitle() ? row.translated(0, row.height()) : titleRect(row);
            if (compact()) {
                const int timeWidth = compactTimeWidth(link);
                link.adjust(timeWidth, 0, 0, 0);
            }
            link.setWidth(qMin(link.width(), taskAction->sizeHint().width()));
            taskAction->setGeometry(link.adjusted(0, -1, 0, 1));
            taskAction->setVisible(link.width() >= taskAction->minimumSizeHint().width());
        }
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setBrush(underMouse() || isDown() ? fill.lighter(115) : fill);
        painter.setPen(hasFocus() ? Theme::color("borderFocus") : fill.lighter(140));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        painter.fillRect(1, 1, 3, height() - 2, accent);

        const QRect row = firstRow();
        QRect label = textRect(row);
        if (showsTypeIcon(row)) {
            typeIcon.paint(&painter, iconRect(row.left(), row).adjusted(2, 2, -2, -2));
        }
        if (showsPriority(label)) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(Theme::color("taskPriority"));
            painter.drawEllipse(QRect(label.left(), row.center().y() - 3, 6, 6));
            painter.restore();
            label.adjust(9, 0, 0, 0);
        }

        const QFontMetrics metrics = fontMetrics();
        const auto drawLabel = [&](const QRect &area, const QString &text) {
            if (area.width() > 0) {
                painter.drawText(area, Qt::AlignVCenter | Qt::TextSingleLine,
                                 metrics.elidedText(text, Qt::ElideRight, area.width()));
            }
        };

        painter.setPen(Theme::color("textPrimary"));
        if (compact()) {
            const QString &compactTime = showCompactRange ? time : startTime;
            const int timeWidth = compactTimeWidth(label);
            if (timeWidth > 0) {
                drawLabel(QRect(label.left(), label.top(), timeWidth, label.height()), compactTime);
                label.adjust(timeWidth, 0, 0, 0);
            }
        }
        if (!taskAction || separateTitle() || taskAction->isHidden()) {
            drawLabel(label, title);
        }

        if (!compact()) {
            painter.setPen(Theme::color("textSecondary"));
            const int detailRow = separateTitle() ? 2 : 1;
            QRect detail = row.translated(0, detailRow * row.height());
            drawLabel(detail, time);
            if (!nodeName.isEmpty() && detail.bottom() + row.height() < height() - 1) {
                detail.translate(0, row.height());
                drawLabel(detail, nodeName);
            }
            if (!contextName.isEmpty() && detail.bottom() + row.height() < height() - 1) {
                detail.translate(0, row.height());
                if (!contextImage.isNull()) {
                    contextImage.paint(&painter, iconRect(detail.left(), detail).adjusted(2, 2, -2, -2));
                    detail.adjust(iconWidth, 0, 0, 0);
                }
                drawLabel(detail, contextName);
            }
        }
    }

private:
    static constexpr int iconWidth = 17;

    bool compact() const {
        return height() < 2 * fontMetrics().height() + 6;
    }

    QRect firstRow() const {
        const int textHeight = fontMetrics().height();
        return {8, compact() ? (height() - textHeight) / 2 : 3, width() - 13, textHeight};
    }

    static QRect iconRect(const int x, const QRect &row) {
        return {x, row.center().y() - iconWidth / 2, iconWidth, iconWidth};
    }

    bool separateTitle() const {
        return distinctTitle && height() >= 3 * fontMetrics().height() + 6;
    }

    bool showsTypeIcon(const QRect &row) const {
        return row.width() >= iconWidth && (!taskAction || (!taskIsTypeIcon && separateTitle()));
    }

    QRect textRect(QRect row) const {
        if (showsTypeIcon(row)) {
            row.adjust(iconWidth + 2, 0, 0, 0);
        }
        for (const auto *action : {entryAction, nodeAction}) {
            if (action && !action->isHidden()) {
                row.adjust(0, 0, -iconWidth, 0);
            }
        }
        return row;
    }

    QRect titleRect(const QRect &row) const {
        QRect label = textRect(row);
        if (showsPriority(label)) {
            label.adjust(9, 0, 0, 0);
        }
        return label;
    }

    bool showsPriority(const QRect &label) const {
        return important && label.width() >= 15;
    }

    int compactTimeWidth(const QRect &label) const {
        const auto metrics = fontMetrics();
        const QString &compactTime = showCompactRange ? time : startTime;
        const int timeWidth = metrics.horizontalAdvance(compactTime) + metrics.horizontalAdvance("  ");
        const int titleWidth = taskAction ? qMin(taskAction->sizeHint().width(), 64)
            : isFlashcardSession ? metrics.horizontalAdvance(title) : showCompactRange ? 0 : 34;
        return label.width() >= timeWidth + titleWidth ? timeWidth : 0;
    }

    QToolButton *createLink(const QIcon &icon, const QString &name) {
        auto *button = new QToolButton(this);
        button->setIcon(icon);
        button->setIconSize(Theme::iconSize("iconTiny"));
        button->setAccessibleName(name);
        button->setToolTip(QStringLiteral("<qt>%1</qt>").arg(name.toHtmlEscaped()));
        button->setFocusPolicy(Qt::StrongFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(Theme::style(Theme::calendarEntryLink));
        return button;
    }

    QString title;
    QString startTime;
    QString time;
    QString nodeName;
    QString contextName;
    QIcon contextImage;
    QIcon typeIcon;
    QColor fill;
    QColor accent;
    bool important;
    bool showCompactRange;
    bool isFlashcardSession;
    bool taskIsTypeIcon;
    TaskLink *taskAction;
    bool distinctTitle;
    QToolButton *entryAction;
    QToolButton *nodeAction;
};

} // namespace

class CalendarView::TimeGrid final : public QWidget {
public:
    TimeGrid(CalendarView &calendar, QScrollArea &scroll)
        : QWidget(&scroll), calendar(calendar), weekHeader(new QWidget(scroll.viewport())),
          currentTimeLine(new QWidget(this)), currentTimeLabel(new QLabel(this)) {
        weekHeader->setAttribute(Qt::WA_StyledBackground);
        weekHeader->setStyleSheet(Theme::style(Theme::calendarWeekSurface));
        weekHeader->hide();
        for (QLabel *&day : weekDays) {
            day = new QLabel(weekHeader);
            day->setAlignment(Qt::AlignCenter);
        }
        currentTimeLine->setAttribute(Qt::WA_StyledBackground);
        currentTimeLine->setStyleSheet(Theme::style(Theme::calendarCurrentTimeLine));
        currentTimeLine->setAttribute(Qt::WA_TransparentForMouseEvents);
        currentTimeLine->hide();
        currentTimeLabel->setStyleSheet(Theme::style(Theme::calendarCurrentTimeLabel));
        currentTimeLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        currentTimeLabel->hide();
    }

    void setRange(const QDate first, const int dayCount, const std::vector<CalendarEntry> &entries) {
        for (const auto &day : positionedDays) {
            for (const PositionedEntry &entry : day) {
                entry.button->hide();
                entry.button->deleteLater();
            }
        }

        firstDate = first;
        firstDayStart = first.startOfDay();
        positionedDays.clear();
        positionedDays.resize(dayCount);
        gridBottom = isWeek() ? gridTop() + 24 * hourHeight : timePosition(first.addDays(1).startOfDay());

        for (int column = 0; column < dayCount; ++column) {
            const QDate date = first.addDays(column);
            const QDateTime dayStart = date.startOfDay();
            const QDateTime dayEnd = date.addDays(1).startOfDay();
            auto &day = positionedDays[column];
            for (const CalendarEntry &entry : entries) {
                if (!occursOnDay(entry, dayStart, dayEnd)) {
                    continue;
                }

                const int start = timePosition(std::max(dayStart, entry.startAt));
                const int top = std::min(start, gridBottom - entryMinimumHeight);
                int end = top;
                if (entry.endAt) {
                    end = *entry.endAt >= dayEnd ? gridBottom : timePosition(*entry.endAt);
                }
                day.push_back({top, std::max(end, top + entryMinimumHeight),
                               calendar.createEntryButton(entry, this)});
            }
            assignColumns(day);

            if (isWeek()) {
                QLabel *label = weekDays[column];
                label->setText(germanUiLocale().toString(date, "ddd, d.M."));
                label->setStyleSheet(date == calendar.today
                    ? Theme::style(Theme::calendarTodayHeading)
                    : Theme::style(Theme::calendarWeekdayHeading));
            }
        }

        setFixedHeight(gridBottom + gridPadding);
        positionItems();
        for (const auto &day : positionedDays) {
            for (const PositionedEntry &entry : day) {
                entry.button->show();
            }
        }
        weekHeader->setVisible(isWeek());
        weekHeader->raise();
        showCurrentTime(QDateTime::currentDateTime());
        update();
    }

    void showCurrentTime(const QDateTime &now) {
        const qint64 day = firstDate.daysTo(now.date());
        if (day < 0 || day >= static_cast<int>(positionedDays.size())) {
            currentTimeLine->hide();
            currentTimeLabel->hide();
            return;
        }

        const int x = dayBoundary(static_cast<int>(day));
        const int right = dayBoundary(static_cast<int>(day) + 1);
        const int y = timePosition(now);
        currentTimeLine->setGeometry(x, y, right - x, 2);
        currentTimeLine->show();
        currentTimeLine->raise();
        currentTimeLabel->setText(now.time().toString("HH:mm"));
        currentTimeLabel->adjustSize();
        currentTimeLabel->move(x, y + 1 - currentTimeLabel->height() / 2);
        currentTimeLabel->show();
        currentTimeLabel->raise();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::color("surfaceBase"));
        painter.fillRect(0, 0, timeGutterWidth, height(), Theme::color("surfaceRaised"));

        if (isWeek()) {
            const qint64 currentColumn = firstDate.daysTo(calendar.today);
            if (currentColumn >= 0 && currentColumn < daysPerWeek) {
                const int column = static_cast<int>(currentColumn);
                const int x = dayBoundary(column);
                painter.fillRect(x, 0, dayBoundary(column + 1) - x, height(), Theme::color("calendarTodaySurface"));
            }
        }

        for (int hour = 0, y = gridTop(); y < gridBottom; ++hour, y += hourHeight) {
            const int halfHour = y + hourHeight / 2;
            painter.setPen(Theme::color("borderSubtle"));
            painter.drawLine(timeGutterWidth, y, width(), y);
            if (halfHour < gridBottom) {
                painter.setPen(Theme::color("calendarMinorGrid"));
                painter.drawLine(timeGutterWidth, halfHour, width(), halfHour);
            }

            const QTime time = isWeek() ? QTime(hour, 0) : firstDayStart.addSecs(hour * 3600).time();
            painter.setPen(Theme::color("textSecondary"));
            painter.drawText(0, y - gridPadding, timeGutterWidth - 10, 2 * gridPadding,
                             Qt::AlignRight | Qt::AlignVCenter, time.toString("HH:mm"));
        }

        painter.setPen(Theme::color("borderSubtle"));
        painter.drawLine(timeGutterWidth, gridBottom, width(), gridBottom);
        for (int day = 0; day < static_cast<int>(positionedDays.size()); ++day) {
            const int x = dayBoundary(day);
            painter.drawLine(x, 0, x, height());
        }
    }

    void resizeEvent(QResizeEvent *) override {
        positionItems();
        showCurrentTime(QDateTime::currentDateTime());
    }

private:
    struct PositionedEntry {
        int top;
        int bottom;
        QAbstractButton *button;
        int column = 0;
        int columnCount = 1;
    };

    bool isWeek() const {
        return positionedDays.size() == daysPerWeek;
    }

    int gridTop() const {
        return gridPadding + (isWeek() ? weekdayHeaderHeight : 0);
    }

    int timePosition(const QDateTime &time) const {
        const qint64 milliseconds = isWeek()
            ? time.toLocalTime().time().msecsSinceStartOfDay()
            : firstDayStart.msecsTo(time);
        return gridTop() + static_cast<int>(milliseconds * hourHeight / millisecondsPerHour);
    }

    int dayBoundary(const int column) const {
        const int available = std::max(0, width() - timeGutterWidth);
        return timeGutterWidth + available * column / static_cast<int>(positionedDays.size());
    }

    static void assignColumns(std::vector<PositionedEntry> &entries) {
        std::ranges::sort(entries, [](const PositionedEntry &left, const PositionedEntry &right) {
            return left.top == right.top ? left.bottom > right.bottom : left.top < right.top;
        });

        for (auto first = entries.begin(); first != entries.end();) {
            // Connected overlaps share a column count, with columns reused as entries end.
            std::vector<int> columnEnds;
            int groupEnd = first->bottom;
            auto next = first;
            for (; next != entries.end() && next->top < groupEnd; ++next) {
                const auto column = std::ranges::find_if(columnEnds, [top = next->top](const int end) {
                    return end <= top;
                });
                next->column = static_cast<int>(column - columnEnds.begin());
                if (column == columnEnds.end()) {
                    columnEnds.push_back(next->bottom);
                } else {
                    *column = next->bottom;
                }
                groupEnd = std::max(groupEnd, next->bottom);
            }

            for (auto entry = first; entry != next; ++entry) {
                entry->columnCount = static_cast<int>(columnEnds.size());
            }
            first = next;
        }
    }

    void positionItems() {
        for (int day = 0; day < static_cast<int>(positionedDays.size()); ++day) {
            const int x = dayBoundary(day);
            const int dayWidth = dayBoundary(day + 1) - x;
            if (isWeek()) {
                weekDays[day]->setGeometry(x, 0, dayWidth, weekdayHeaderHeight);
            }

            const int margin = std::min(4, dayWidth / 6);
            const int availableWidth = dayWidth - 2 * margin;
            for (const PositionedEntry &entry : positionedDays[day]) {
                const int left = availableWidth * entry.column / entry.columnCount;
                const int right = availableWidth * (entry.column + 1) / entry.columnCount;
                const int columnWidth = right - left;
                entry.button->setGeometry(x + margin + left, entry.top,
                                          columnWidth - std::min(margin, columnWidth / 4),
                                          entry.bottom - entry.top);
            }
        }
        weekHeader->setGeometry(0, 0, width(), weekdayHeaderHeight);
    }

    CalendarView &calendar;
    QWidget *weekHeader;
    std::array<QLabel *, daysPerWeek> weekDays;
    QWidget *currentTimeLine;
    QLabel *currentTimeLabel;
    QDate firstDate;
    QDateTime firstDayStart;
    int gridBottom = 0;
    std::vector<std::vector<PositionedEntry>> positionedDays;
};

CalendarView::CalendarView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), dateLabel(new QLabel(this)),
      viewButtons(new QButtonGroup(this)), pages(new QStackedWidget(this)),
      monthScroll(new QScrollArea(pages)), routineDetails(new QScrollArea(this)) {
    constexpr int headerButtonHeight = 32;
    const int horizontalInset = Theme::metric("spaceMd");
    const int verticalInset = Theme::metric("spaceSm");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, horizontalInset, 0);
    layout->setSpacing(0);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(horizontalInset, verticalInset, 0, verticalInset);
    header->setSpacing(Theme::metric("spaceXs"));
    dateLabel->setStyleSheet(Theme::style(Theme::calendarDateLabel));
    dateLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(dateLabel, 1);

    auto *previous = new QToolButton(this);
    previous->setArrowType(Qt::LeftArrow);
    previous->setAccessibleName("Zurück");
    previous->setToolTip(previous->accessibleName());
    auto *next = new QToolButton(this);
    next->setArrowType(Qt::RightArrow);
    next->setAccessibleName("Weiter");
    next->setToolTip(next->accessibleName());
    auto *todayButton = new QToolButton(this);
    todayButton->setText("Heute");

    for (auto *button : {previous, todayButton, next}) {
        button->setMinimumSize(28, headerButtonHeight);
        button->setStyleSheet(Theme::style(Theme::calendarToolButton));
        header->addWidget(button);
    }
    header->addSpacing(Theme::metric("spaceSm"));
    auto *viewModeLayout = new QHBoxLayout;
    viewModeLayout->setSpacing(0);
    const std::array modeNames{"Tag", "Woche", "Monat"};
    for (int index = 0; index < static_cast<int>(modeNames.size()); ++index) {
        auto *button = new QToolButton(this);
        button->setText(modeNames[index]);
        button->setCheckable(true);
        button->setMinimumHeight(headerButtonHeight);
        button->setProperty("joinedToNext", index + 1 < static_cast<int>(modeNames.size()));
        button->setStyleSheet(Theme::style(Theme::calendarToolButton));
        viewButtons->addButton(button, index);
        viewModeLayout->addWidget(button);
    }
    header->addLayout(viewModeLayout);
    auto *detailsButton = new QToolButton(this);
    detailsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    detailsButton->setIcon(Icons::get(Icons::Sidebar));
    detailsButton->setIconSize(Theme::iconSize("iconStandard"));
    detailsButton->setAccessibleName("Details");
    detailsButton->setToolTip("Details ausblenden");
    detailsButton->setCheckable(true);
    detailsButton->setChecked(true);
    detailsButton->setMinimumHeight(headerButtonHeight);
    detailsButton->setStyleSheet(Theme::style(Theme::calendarToolButton));
    header->addWidget(detailsButton);
    layout->addLayout(header);

    auto *timeScroll = new QScrollArea(pages);
    for (auto *scroll : {timeScroll, monthScroll}) {
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidgetResizable(true);
        pages->addWidget(scroll);
    }
    grid = new TimeGrid(*this, *timeScroll);
    timeScroll->setWidget(grid);
    timeScroll->verticalScrollBar()->setSingleStep(hourHeight / 2);
    auto *body = new QHBoxLayout;
    body->setSpacing(Theme::metric("spaceSm"));
    body->addWidget(pages, 1);
    routineDetails->setObjectName("calendarRoutineDetails");
    routineDetails->setFrameShape(QFrame::NoFrame);
    routineDetails->setStyleSheet(Theme::style(R"(
        QScrollArea#calendarRoutineDetails { border-left: ${borderWidth}px solid ${borderSubtle}; }
    )"));
    routineDetails->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    routineDetails->setWidgetResizable(true);
    routineDetails->setFixedWidth(280);
    body->addWidget(routineDetails);
    layout->addLayout(body, 1);

    connect(detailsButton, &QToolButton::toggled, this, [this, detailsButton](const bool shown) {
        detailsButton->setToolTip(shown ? "Details ausblenden" : "Details einblenden");
        routineDetails->setVisible(shown);
        renderRoutineDetails();
    });

    connect(previous, &QToolButton::clicked, this, [this] { navigate(-1); });
    connect(next, &QToolButton::clicked, this, [this] { navigate(1); });
    connect(todayButton, &QToolButton::clicked, this, [this] {
        showDate(QDate::currentDate(), viewMode);
    });
    connect(viewButtons, &QButtonGroup::idClicked, this, [this](const int id) {
        showDate(selectedDate, static_cast<ViewMode>(id));
    });

    showDate(today, ViewMode::Day);
    timeScroll->verticalScrollBar()->setValue(6 * hourHeight);

    auto *clock = new QTimer(this);
    clock->setSingleShot(true);
    clock->setTimerType(Qt::PreciseTimer);
    const auto updateClock = [this, clock] {
        const QDateTime now = QDateTime::currentDateTime();
        if (today != now.date()) {
            today = now.date();
            renderCalendar();
            renderRoutineDetails();
        } else if (viewMode != ViewMode::Month) {
            grid->showCurrentTime(now);
        }
        clock->start(60'000 - now.time().msecsSinceStartOfDay() % 60'000);
    };
    connect(clock, &QTimer::timeout, this, updateClock);
    updateClock();

    connect(&apiClient, &ApiClient::calendarEntriesReceived, this,
            [this](const std::vector<CalendarEntry> &receivedEntries) {
                entries = receivedEntries;
                renderCalendar();
            });
    connect(&apiClient, &ApiClient::flashcardSessionsReceived, this,
            [this](const std::vector<FlashcardSession> &sessions) {
                sessionEntries.clear();
                for (const FlashcardSession &session : sessions) {
                    sessionEntries.push_back({
                        .id = session.id,
                        .name = flashcardSessionTitle(session.cardCount),
                        .startAt = session.startedAt,
                        .endAt = session.endedAt,
                        .isFlashcardSession = true
                    });
                }
                renderCalendar();
            });
    connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &receivedTasks) {
        tasks = receivedTasks;
        renderCalendar();
        renderRoutineDetails();
    });
    connect(&apiClient, &ApiClient::routinesReceived, this, [this](const std::vector<Routine> &routines) {
        flexiblePeriods.clear();
        for (const Routine &routine : routines) {
            if (!routine.settings.flexiblePeriod.isEmpty()) {
                flexiblePeriods.insert(routine.id, routine.settings.flexiblePeriod);
            }
        }
        renderRoutineDetails();
    });
    connect(&apiClient, &ApiClient::contextsReceived, this, [this](const std::vector<Context> &receivedContexts) {
        contexts = receivedContexts;
        renderCalendar();
    });
    connect(&apiClient, &ApiClient::metadataReceived, this, &CalendarView::renderCalendar);
    const auto reloadEntries = [this] { apiClient.getCalendarEntries(); };
    connect(&apiClient, &ApiClient::calendarEntryCreated, this, reloadEntries);
    connect(&apiClient, &ApiClient::calendarEntryUpdated, this, reloadEntries);
    connect(&apiClient, &ApiClient::calendarEntryDeleted, this, reloadEntries);
    connect(&apiClient, &ApiClient::taskDeleted, this, reloadEntries);
    connect(&apiClient, &ApiClient::taskUpdated, this, reloadEntries);
    connect(&apiClient, &ApiClient::routineCreated, this, reloadEntries);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, reloadEntries);
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, reloadEntries);
    connect(&apiClient, &ApiClient::routinesChanged, this, reloadEntries);
    const auto reloadRoutines = [this] { apiClient.getRoutines(); };
    connect(&apiClient, &ApiClient::routineCreated, this, reloadRoutines);
    connect(&apiClient, &ApiClient::routinesChanged, this, reloadRoutines);
    reloadEntries();
    reloadRoutines();
    apiClient.getTasks();
    apiClient.getContexts();
}

void CalendarView::showDate(const QDate date, const ViewMode mode) {
    selectedDate = date;
    viewMode = mode;
    viewButtons->button(static_cast<int>(mode))->setChecked(true);
    renderCalendar();
    renderRoutineDetails();
    if (mode == ViewMode::Month) {
        monthScroll->verticalScrollBar()->setValue(0);
    }
}

void CalendarView::navigate(const int step) {
    switch (viewMode) {
        case ViewMode::Day: showDate(selectedDate.addDays(step), viewMode); break;
        case ViewMode::Week: showDate(selectedDate.addDays(daysPerWeek * step), viewMode); break;
        case ViewMode::Month: showDate(selectedDate.addMonths(step), viewMode); break;
    }
}

void CalendarView::renderCalendar() {
    auto calendarItems = entries;
    calendarItems.insert(calendarItems.end(), sessionEntries.begin(), sessionEntries.end());
    std::ranges::stable_sort(calendarItems, {}, &CalendarEntry::startAt);

    switch (viewMode) {
        case ViewMode::Day:
            dateLabel->setText(germanUiLocale().toString(selectedDate, "dddd, d. MMMM yyyy"));
            grid->setRange(selectedDate, 1, calendarItems);
            break;
        case ViewMode::Week: {
            const QDate monday = mondayOf(selectedDate);
            const QDate sunday = monday.addDays(daysPerWeek - 1);
            dateLabel->setText(germanUiLocale().toString(monday, monday.year() == sunday.year() ? "dd.MM." : "dd.MM.yyyy")
                               + " – " + germanUiLocale().toString(sunday, "dd.MM.yyyy"));
            grid->setRange(monday, daysPerWeek, calendarItems);
            break;
        }
        case ViewMode::Month:
            dateLabel->setText(germanUiLocale().toString(selectedDate, "MMMM yyyy"));
            renderMonth(calendarItems);
            break;
    }
    pages->setCurrentIndex(viewMode == ViewMode::Month ? 1 : 0);
}

void CalendarView::renderRoutineDetails() {
    if (routineDetails->isHidden()) {
        return;
    }

    QDate first = selectedDate;
    QDate next = first.addDays(1);
    QString period = "Daily";
    if (viewMode == ViewMode::Week) {
        first = mondayOf(selectedDate);
        next = first.addDays(daysPerWeek);
        period = "Weekly";
    } else if (viewMode == ViewMode::Month) {
        first = QDate(selectedDate.year(), selectedDate.month(), 1);
        next = first.addMonths(1);
        period = "Monthly";
    }
    const QTimeZone zone("Europe/Berlin");
    const auto now = QDateTime::currentDateTimeUtc();
    const auto rangeStart = first.startOfDay(zone);
    const auto rangeEnd = next.startOfDay(zone);

    auto *panel = new QWidget;
    auto *cards = new QVBoxLayout(panel);
    const int inset = Theme::metric("spaceSm");
    cards->setContentsMargins(inset, inset, inset, inset);
    cards->setSpacing(inset);
    auto *heading = new QLabel("Ungeplante Routinen", panel);
    heading->setStyleSheet(Theme::style(Theme::calendarUpcomingHeading));
    cards->addWidget(heading);

    const auto cardStyle = Theme::style(R"(
        QFrame#unscheduledRoutineCard {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderSubtle};
            border-left: 3px solid ${calendarRoutineAccent};
        }
    )");
    for (const Task &task : tasks) {
        if (!task.routine || !task.isOpen()) {
            continue;
        }
        const auto &execution = *task.routine;
        if (flexiblePeriods.value(execution.routineId) != period || execution.scheduledAt.isValid()
            || execution.windowEnd <= now || execution.windowStart < rangeStart
            || execution.windowStart >= rangeEnd) {
            continue;
        }

        auto *card = new QFrame(panel);
        card->setObjectName("unscheduledRoutineCard");
        card->setStyleSheet(cardStyle);
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(inset + 3, inset, inset, inset);
        cardLayout->setSpacing(Theme::metric("spaceXs"));

        cardLayout->addWidget(new TaskLink(apiClient, task, card));

        const QString duration = task.estimatedEffortMinutes == 1
            ? QStringLiteral("1 Minute") : QString("%1 Minuten").arg(*task.estimatedEffortMinutes);
        const QString window = routineWindowText(task);
        auto *detail = new QLabel(duration + "\n" + window, card);
        detail->setWordWrap(true);
        detail->setStyleSheet(Theme::style("color: ${textSecondary};"));
        cardLayout->addWidget(detail);
        auto *schedule = new QPushButton("Termin einplanen", card);
        schedule->setAccessibleName("Termin einplanen – " + task.name);
        cardLayout->addWidget(schedule, 0, Qt::AlignLeft);
        connect(schedule, &QPushButton::clicked, this, [this, taskId = task.id] {
            const auto found = std::ranges::find(tasks, taskId, &Task::id);
            if (found != tasks.end()) {
                const Task task = *found;
                showRoutineScheduleDialog(this, apiClient, task, selectedDate);
            }
        });
        cards->addWidget(card);
    }
    if (cards->count() == 1) {
        auto *empty = new QLabel("Keine ungeplanten Routinen in diesem Zeitraum.", panel);
        empty->setWordWrap(true);
        cards->addWidget(empty);
    }
    cards->addStretch();

    if (auto *previous = routineDetails->takeWidget()) {
        previous->deleteLater();
    }
    routineDetails->setWidget(panel);
}

void CalendarView::renderMonth(const std::vector<CalendarEntry> &calendarItems) {
    const QDate firstOfMonth(selectedDate.year(), selectedDate.month(), 1);
    const QDate firstCell = mondayOf(firstOfMonth);
    const int cellCount = firstOfMonth.dayOfWeek() - 1 + firstOfMonth.daysInMonth();
    const int weekCount = (cellCount + daysPerWeek - 1) / daysPerWeek;

    auto *month = new QWidget;
    QPalette monthPalette = month->palette();
    monthPalette.setColor(QPalette::Window, Theme::color("borderSubtle"));
    month->setPalette(monthPalette);

    auto *tiles = new QGridLayout(month);
    tiles->setContentsMargins(1, 1, 1, 1);
    tiles->setSpacing(1);
    for (int column = 0; column < daysPerWeek; ++column) {
        auto *label = new QLabel(germanUiLocale().dayName(column + 1, QLocale::ShortFormat), month);
        label->setAlignment(Qt::AlignCenter);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        label->setFixedHeight(weekdayHeaderHeight);
        label->setStyleSheet(Theme::style(Theme::calendarMonthHeading));
        tiles->addWidget(label, 0, column);
        tiles->setColumnStretch(column, 1);
    }

    for (int week = 0; week < weekCount; ++week) {
        tiles->setRowStretch(week + 1, 1);
        for (int column = 0; column < daysPerWeek; ++column) {
            const QDate date = firstCell.addDays(week * daysPerWeek + column);
            const bool inMonth = date.month() == firstOfMonth.month();
            auto *cell = new QWidget(month);
            cell->setMinimumHeight(74);
            cell->setAutoFillBackground(true);
            QPalette cellPalette = cell->palette();
            cellPalette.setColor(QPalette::Window, Theme::color(date == today
                ? "calendarTodaySurface" : inMonth ? "surfaceBase" : "surfaceRaised"));
            cell->setPalette(cellPalette);
            tiles->addWidget(cell, week + 1, column);

            auto *items = new QVBoxLayout(cell);
            const int inset = Theme::metric("spaceXs");
            items->setContentsMargins(inset, inset, inset, inset);
            items->setSpacing(Theme::metric("spaceTight"));

            auto *dateButton = new QToolButton(cell);
            dateButton->setText(QString::number(date.day()));
            dateButton->setAccessibleName(germanUiLocale().toString(date, "dddd, d. MMMM yyyy"));
            dateButton->setFixedSize(26, 23);
            dateButton->setStyleSheet(Theme::style(Theme::calendarMonthDay).arg(inMonth ? Theme::value("textPrimary") : Theme::value("textSecondary")));
            connect(dateButton, &QToolButton::clicked, this, [this, date] {
                showDate(date, ViewMode::Day);
            });
            items->addWidget(dateButton, 0, Qt::AlignLeft);

            const QDateTime start = date.startOfDay();
            const QDateTime end = date.addDays(1).startOfDay();
            for (const CalendarEntry &entry : calendarItems) {
                if (occursOnDay(entry, start, end)) {
                    auto *button = createEntryButton(entry, cell);
                    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                    button->setFixedHeight(entryMinimumHeight);
                    items->addWidget(button);
                }
            }
            items->addStretch();
        }
    }

    const int scrollPosition = monthScroll->verticalScrollBar()->value();
    if (auto *previous = monthScroll->takeWidget()) {
        previous->deleteLater();
    }
    monthScroll->setWidget(month);
    monthScroll->verticalScrollBar()->setValue(scrollPosition);
}

QAbstractButton *CalendarView::createEntryButton(const CalendarEntry &entry, QWidget *parent) {
    const Task *task = findLinkedTask(entry);
    auto contextId = entry.contextId;
    if (!contextId && task && task->contextIds.size() == 1) {
        contextId = task->contextIds.front();
    }
    const auto context = contextId ? std::ranges::find(contexts, *contextId, &Context::id) : contexts.end();
    const bool important = task && importantTaskPriority(apiClient.metadata(), task->priorityId);
    auto *button = new CalendarEntryButton(apiClient, entry, task, context == contexts.end() ? nullptr : &*context,
                                           important, parent);
    if (task) {
        if (task->domainNodeId) {
            connect(button->nodeButton(), &QToolButton::clicked, this,
                    [this, id = *task->domainNodeId, title = task->domainNodeName] {
                        emit openDomainNodeRequested(id, title);
                    });
        }
    }
    if (entry.isFlashcardSession || (entry.routineExecutionId && !entry.routineSystemTaskId && !entry.systemTaskId)) {
        button->setCursor(Qt::ArrowCursor);
        button->setContextMenuPolicy(Qt::NoContextMenu);
    } else {
        connect(button, &QAbstractButton::clicked, this, [this, id = entry.id] {
            openEditDialog(id);
        });
        connect(button, &QWidget::customContextMenuRequested, this,
                [this, button, id = entry.id](const QPoint &point) {
                    showEntryContextMenu(id, button->mapToGlobal(point));
                });
    }
    return button;
}

void CalendarView::openCreateDialog() {
    QDateTime initialStart = QDateTime::currentDateTime();
    initialStart.setDate(selectedDate);
    const auto entry = showCalendarEntryDialog(this, "Kalendereintrag erstellen", {
        .startAt = initialStart,
        .endAt = initialStart.addSecs(3600),
        .isReminder = true
    }, "Erstellen", false);
    if (entry) {
        apiClient.createCalendarEntry(*entry);
    }
}

void CalendarView::refresh() {
    apiClient.generateRoutineExecutions();
    apiClient.getFlashcardSessions();
}

void CalendarView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        apiClient.getFlashcardSessions();
    }
}

void CalendarView::openEditDialog(const int id) {
    if (const auto *entry = findEntry(id)) {
        if (entry->routineExecutionId && entry->systemTaskId) {
            if (const auto *task = findLinkedTask(*entry); task && task->routine) {
                const Task selected = *task;
                showRoutineScheduleDialog(this, apiClient, selected);
            }
        } else {
            editCalendarEntry(this, apiClient, *entry);
        }
    }
}

void CalendarView::showEntryContextMenu(const int id, const QPoint &position) {
    const CalendarEntry *entryPointer = findEntry(id);
    if (entryPointer == nullptr) {
        return;
    }
    const CalendarEntry entry = *entryPointer;
    if (entry.routineExecutionId && entry.systemTaskId) {
        if (const auto *task = findLinkedTask(entry); task && task->routine) {
            TaskLink::showMenu(this, apiClient, *task, position);
        }
        return;
    }

    QMenu menu(this);
    if (const Task *task = findLinkedTask(entry)) {
        menu.addAction(Icons::get(Icons::Checklist), "Aufgabe öffnen", this, [this, id = task->id] {
            TaskLink::openTask(this, apiClient, id);
        });
        if (task->domainNodeId) {
            menu.addAction(Icons::get(Icons::Node), "Aufschrieb öffnen", this,
                           [this, id = *task->domainNodeId, title = task->domainNodeName] {
                               emit openDomainNodeRequested(id, title);
                           });
        }
        menu.addSeparator();
    }
    QAction *editAction = menu.addAction(
        Icons::get(Icons::Edit),
        "Bearbeiten"
    );
    editAction->setEnabled(!entry.isLocked);
    QAction *unlockAction = entry.isLocked ? menu.addAction("Entsperren") : nullptr;
    menu.addSeparator();
    QAction *deleteAction = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    deleteAction->setEnabled(!entry.isLocked);

    QAction *selectedAction = menu.exec(position);
    if (selectedAction == editAction) {
        openEditDialog(id);
    } else if (selectedAction == deleteAction) {
        apiClient.deleteCalendarEntry(id);
    } else if (unlockAction && selectedAction == unlockAction) {
        CreateCalendarEntry updatedEntry = editableCalendarEntry(entry);
        updatedEntry.isLocked = false;
        apiClient.updateCalendarEntry(id, updatedEntry);
    }
}

const CalendarEntry *CalendarView::findEntry(const int id) const {
    for (const CalendarEntry &entry : entries) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

const Task *CalendarView::findLinkedTask(const CalendarEntry &entry) const {
    const auto id = entry.systemTaskId ? entry.systemTaskId : entry.routineSystemTaskId;
    const auto task = id ? std::ranges::find(tasks, *id, &Task::id) : tasks.end();
    return task == tasks.end() ? nullptr : &*task;
}
