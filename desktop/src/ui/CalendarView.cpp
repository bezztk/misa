#include "CalendarView.h"
#include "WorkspaceManager.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "../api/ApiClient.h"
#include "CalendarEntryDialog.h"
#include "DomainNodeLink.h"
#include "LearningUi.h"
#include "RoutineView.h"
#include "TaskLink.h"
#include "TaskRatingBadges.h"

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
#include <utility>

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
    return {};
}

} // namespace

class CalendarView::EntryButton final : public QAbstractButton {
public:
    EntryButton(ApiClient &apiClient, const CalendarEntry &entry, const Task *task,
                const std::vector<const Context *> &contexts, const bool highlighted, QWidget *parent)
        : QAbstractButton(parent),
          title(task ? task->name : entry.name),
          appointmentTitle(task && task->name != entry.name ? entry.name : QString()),
          startTime(entry.startAt.toLocalTime().toString("HH:mm")),
          timeRange(entry.endAt ? startTime + " – " + entry.endAt->toLocalTime().toString("HH:mm") : startTime),
          reminder(entry.isReminder()),
          highlighted(highlighted),
          typeIcon(reminder ? Icons::get(Icons::Clock) : calendarEntryIcon(entry)),
          fill(Theme::color(entry.isFlashcardSession ? "flashcardSessionSurface"
              : entry.routineExecutionId ? "calendarRoutineSurface" : "surfaceRaised")),
          accent(Theme::color(reminder ? "calendarReminder" : entry.isFlashcardSession ? "flashcardSessionAccent"
              : entry.routineExecutionId ? "calendarRoutineAccent" : "calendarEntryAccent")),
          titleFont(font()),
          timeFont(font()),
          detailFont(font()),
          taskAction(task ? new TaskLink(apiClient, *task, this) : nullptr),
          ratings(task ? TaskRatingBadges(apiClient.metadata(), *task) : TaskRatingBadges()) {
        titleFont.setPixelSize(Theme::metric("fontBody"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        timeFont.setPixelSize(Theme::metric("fontCaption"));
        timeFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        if (taskAction) {
            taskAction->setFont(titleFont);
        }

        const auto dateFormat = "dd.MM.yyyy, HH:mm";
        QString date = germanUiLocale().toString(entry.startAt.toLocalTime(), dateFormat);
        if (entry.endAt) {
            date += " – " + germanUiLocale().toString(entry.endAt->toLocalTime(), dateFormat);
            const auto coloredContext = std::ranges::find_if(contexts, [](const Context *context) {
                return context->color.isValid();
            });
            if (coloredContext != contexts.end()) {
                accent = (*coloredContext)->color;
            }
        }
        QStringList details{(reminder ? QStringLiteral("Erinnerung · ") : QString()) + date};
        if (!appointmentTitle.isEmpty()) {
            details.append(title);
        }
        if (task && task->domainNodeId && !task->domainNodeName.isEmpty()) {
            addDetailLink(DomainNodeLink::createInline(apiClient, *task->domainNodeId, task->domainNodeName, this));
            details.append("Knowledge Node: " + task->domainNodeName);
        }
        for (const Context *context : contexts) {
            const QIcon icon = contextIcon(context->icon);
            auto *link = new EntryLink(icon.isNull() ? Icons::get(Icons::Category) : icon,
                context->title, EntryLink::Presentation::Compact, this);
            connect(link, &QPushButton::clicked, this, [&apiClient, id = context->id] {
                emit apiClient.contextOpenRequested(id);
            });
            addDetailLink(link);
            details.append("Kontext: " + context->title);
        }
        details.append(ratings.labels());
        if (entry.isLocked) {
            details.append("Gesperrt");
        }

        setAccessibleName(entry.name);
        setAccessibleDescription(details.join(" · "));
        details.prepend(entry.name);
        setToolTip(QStringLiteral("<qt>%1</qt>").arg(details.join('\n').toHtmlEscaped().replace('\n', "<br>")));
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setContextMenuPolicy(Qt::CustomContextMenu);
    }

    int preferredHeight() const {
        return !detailLinks.empty() || !appointmentTitle.isEmpty() || !ratings.isEmpty()
            ? 2 * rowHeight() + 2 : entryMinimumHeight;
    }

protected:
    void resizeEvent(QResizeEvent *) override {
        const QRect bounds(8, 1, std::max(0, width() - 13), height() - 2);
        QRect row(bounds.left(), bounds.top(), bounds.width(), qMin(rowHeight(), bounds.height()));
        const auto advanceRow = [&] {
            const int top = row.top() + rowHeight();
            if (top + rowHeight() > bounds.bottom() + 1) {
                return false;
            }
            row = QRect(bounds.left(), top, bounds.width(), rowHeight());
            return true;
        };
        const int gap = Theme::metric("spaceXs");
        const auto takeSpace = [&](const int itemWidth) {
            const QRect item(row.topLeft(), QSize(itemWidth, row.height()));
            row.setLeft(row.left() + qMin(row.width(), itemWidth + gap));
            return item;
        };

        const QFontMetrics timeMetrics(timeFont);
        const QFontMetrics titleMetrics(titleFont);
        const int titleWidth = taskAction ? taskAction->sizeHint().width() : titleMetrics.horizontalAdvance(title);
        const int linkInset = taskAction ? taskAction->minimumSizeHint().width() : 0;
        const int minimumTitleWidth = qMin(titleWidth, linkInset + titleMetrics.horizontalAdvance("Mm…"));
        const int rangeWidth = timeMetrics.horizontalAdvance(timeRange);
        const int startWidth = timeMetrics.horizontalAdvance(startTime);
        const int titleSpace = minimumTitleWidth + gap;
        const bool inlineRange = rangeWidth + titleSpace <= row.width();
        const bool separateTime = bounds.height() >= 2 * rowHeight() && !inlineRange
            && (rangeWidth <= row.width() || startWidth + titleSpace > row.width());
        const bool showRange = inlineRange || (separateTime && rangeWidth <= row.width());
        displayedTime = showRange ? timeRange : startTime;
        const int timeWidth = showRange ? rangeWidth : startWidth;

        const int iconSize = Theme::metric("iconTiny");
        const int primaryWidth = timeWidth + (separateTime ? 0 : titleSpace);
        typeIconRect = !typeIcon.isNull() && row.width() >= primaryWidth + iconSize + gap
            ? takeSpace(iconSize) : QRect();
        timeRect = takeSpace(qMin(timeWidth, row.width()));
        if (separateTime) {
            advanceRow();
        }
        titleRect = takeSpace(qMin(titleWidth, row.width()));
        if (taskAction) {
            taskAction->setGeometry(titleRect);
            taskAction->setVisible(titleRect.width() > linkInset);
        }

        advanceRow();
        const auto placeDetail = [&](const int itemWidth) {
            if (itemWidth > bounds.width()) {
                return QRect();
            }
            if (itemWidth > row.width() && !advanceRow()) {
                return QRect();
            }
            return takeSpace(itemWidth);
        };
        appointmentTitleRect = appointmentTitle.isEmpty() ? QRect()
            : placeDetail(QFontMetrics(detailFont).horizontalAdvance(appointmentTitle));
        for (auto *link : detailLinks) {
            const QRect area = placeDetail(link->sizeHint().width());
            link->setGeometry(area);
            link->setVisible(!area.isEmpty());
        }
        ratingsRect = ratings.isEmpty() ? QRect() : placeDetail(ratings.preferredWidth(detailFont));
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setBrush(underMouse() || isDown() ? fill.lighter(115) : fill);
        const QColor border = hasFocus() || highlighted ? Theme::color("borderFocus")
            : reminder ? accent : Theme::color("borderSubtle");
        painter.setPen(border);
        const QRect card = rect().adjusted(0, 0, -1, -1);
        if (reminder) {
            painter.setRenderHint(QPainter::Antialiasing);
            const int radius = Theme::metric("radiusLg");
            painter.drawRoundedRect(card, radius, radius);
        } else {
            painter.drawRect(card);
            painter.fillRect(1, 1, 3, height() - 2, accent);
        }

        if (!typeIconRect.isEmpty()) {
            const int size = Theme::metric("iconTiny");
            typeIcon.paint(&painter, QRect(typeIconRect.left(), typeIconRect.top() + (typeIconRect.height() - size) / 2,
                size, size));
        }
        const auto drawLabel = [&](const QRect &area, const QString &label, const QFont &font, const QColor &color) {
            if (!area.isEmpty()) {
                painter.setFont(font);
                painter.setPen(color);
                painter.drawText(area, Qt::AlignVCenter | Qt::TextSingleLine,
                    painter.fontMetrics().elidedText(label, Qt::ElideRight, area.width()));
            }
        };
        const QColor textColor = Theme::color("textPrimary");
        drawLabel(timeRect, displayedTime, timeFont, reminder ? accent : textColor);
        if (!taskAction || taskAction->isHidden()) {
            drawLabel(titleRect, title, titleFont, textColor);
        }
        drawLabel(appointmentTitleRect, appointmentTitle, detailFont, Theme::color("textSecondary"));
        if (!ratingsRect.isEmpty()) {
            painter.setFont(detailFont);
            ratings.paint(painter, ratingsRect);
        }
    }

private:
    int rowHeight() const {
        return qMax(entryMinimumHeight, QFontMetrics(titleFont).height() + 2);
    }

    void addDetailLink(EntryLink *link) {
        link->setFont(detailFont);
        connect(link, &EntryLink::menuRequested, this, [this](const QPoint &position) {
            emit customContextMenuRequested(mapFromGlobal(position));
        });
        detailLinks.push_back(link);
    }

    QString title;
    QString appointmentTitle;
    QString startTime;
    QString timeRange;
    bool reminder;
    bool highlighted;
    QIcon typeIcon;
    QColor fill;
    QColor accent;
    QFont titleFont;
    QFont timeFont;
    QFont detailFont;
    TaskLink *taskAction;
    TaskRatingBadges ratings;
    std::vector<EntryLink *> detailLinks;
    QString displayedTime;
    QRect typeIconRect;
    QRect timeRect;
    QRect titleRect;
    QRect appointmentTitleRect;
    QRect ratingsRect;
};

class CalendarView::TimeGrid final : public QWidget {
public:
    TimeGrid(CalendarView &calendar, QScrollArea &scroll)
        : QWidget(&scroll), calendar(calendar), scroll(scroll), weekHeader(new QWidget(scroll.viewport())),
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
        highlightedButton = nullptr;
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
        int contentBottom = gridBottom;

        for (int column = 0; column < dayCount; ++column) {
            const QDate date = first.addDays(column);
            const QDateTime dayStart = date.startOfDay();
            const QDateTime dayEnd = date.addDays(1).startOfDay();
            auto &day = positionedDays[column];
            for (const CalendarEntry &entry : entries) {
                if (!occursOnDay(entry, dayStart, dayEnd)) {
                    continue;
                }

                auto *button = calendar.createEntryButton(entry, this);
                const int start = timePosition(std::max(dayStart, entry.startAt));
                const int top = entry.isReminder() ? start : std::min(start, gridBottom - entryMinimumHeight);
                const int bottom = entry.endAt
                    ? std::max(top + entryMinimumHeight, *entry.endAt >= dayEnd ? gridBottom : timePosition(*entry.endAt))
                    : top + button->preferredHeight();
                contentBottom = std::max(contentBottom, bottom);
                if (!entry.isFlashcardSession && calendar.highlightedEntryId == entry.id) {
                    highlightedButton = button;
                }
                day.push_back({top, bottom, button});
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

        setFixedHeight(contentBottom + gridPadding);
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

    void revealHighlightedEntry() {
        if (highlightedButton) {
            highlightedButton->setFocus();
            scroll.verticalScrollBar()->setValue(highlightedButton->y() - hourHeight / 2);
        }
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
    QScrollArea &scroll;
    QAbstractButton *highlightedButton = nullptr;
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
    auto *manageRoutines = new QToolButton(this);
    manageRoutines->setText("Routinen verwalten");
    manageRoutines->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    manageRoutines->setIcon(Icons::get(Icons::Routine));
    manageRoutines->setIconSize(Theme::iconSize("iconStandard"));
    manageRoutines->setMinimumHeight(headerButtonHeight);
    manageRoutines->setStyleSheet(Theme::style(Theme::calendarToolButton));
    header->addWidget(manageRoutines);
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

    connect(manageRoutines, &QToolButton::clicked, this, [this] {
        showRoutineManagementDialog(this, apiClient);
    });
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
                if (const auto id = std::exchange(pendingEntryId, std::nullopt); id && findEntry(*id)) {
                    showEntry(*id);
                    return;
                }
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
    const auto reloadRoutines = [this] { apiClient.getRoutines(); };
    connect(&apiClient, &ApiClient::routineCreated, this, reloadRoutines);
    connect(&apiClient, &ApiClient::routinesChanged, this, reloadRoutines);
    apiClient.getCalendarEntries();
    reloadRoutines();
    apiClient.getTasks();
    apiClient.getContexts();
}

void CalendarView::showEntry(const int id) {
    if (const auto *entry = findEntry(id)) {
        const auto now = QDateTime::currentDateTime();
        const bool ongoing = entry->endAt && entry->startAt <= now && now < *entry->endAt;
        const auto date = ongoing ? now.date() : entry->startAt.toLocalTime().date();
        showDate(date, ViewMode::Day, id);
        grid->revealHighlightedEntry();
    } else {
        pendingEntryId = id;
        apiClient.getCalendarEntries();
    }
}

void CalendarView::showDate(const QDate date, const ViewMode mode, const std::optional<int> entryId) {
    pendingEntryId.reset();
    highlightedEntryId = entryId;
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
                    button->setFixedHeight(button->preferredHeight());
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

CalendarView::EntryButton *CalendarView::createEntryButton(const CalendarEntry &entry, QWidget *parent) {
    const Task *task = findLinkedTask(entry);
    std::vector<const Context *> linkedContexts;
    const auto addContext = [&](const int id) {
        const auto context = std::ranges::find(contexts, id, &Context::id);
        if (context != contexts.end()) {
            linkedContexts.push_back(&*context);
        }
    };
    if (entry.contextId) {
        addContext(*entry.contextId);
    }
    if (task) {
        for (const int id : task->contextIds) {
            if (entry.contextId != id) {
                addContext(id);
            }
        }
    }
    auto *button = new EntryButton(apiClient, entry, task, linkedContexts,
        !entry.isFlashcardSession && highlightedEntryId == entry.id, parent);
    if (entry.isFlashcardSession) {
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
            menu.addAction(Icons::get(Icons::QuillPen), "Knowledge Node öffnen", this,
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
    const auto id = entry.systemTaskId;
    const auto task = id ? std::ranges::find(tasks, *id, &Task::id) : tasks.end();
    return task == tasks.end() ? nullptr : &*task;
}
