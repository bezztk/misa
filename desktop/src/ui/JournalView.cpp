#include "JournalView.h"
#include "WorkspaceManager.h"

#include "../api/ApiClient.h"
#include "DictationDialog.h"
#include "DialogUtils.h"
#include "EntryLink.h"
#include "IconAppearanceEditor.h"
#include "RelationLink.h"
#include "TaskRelationsDialog.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

class JournalCalendarButton final : public QToolButton {
public:
    static constexpr int menuIndicatorWidth = 32;

    explicit JournalCalendarButton(QWidget *parent) : QToolButton(parent) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }

    QSize sizeHint() const override {
        QSize size = QToolButton::sizeHint();
        if (menu()) {
            const int padding = Theme::metric("spaceSm");
            size.setWidth(qMax(size.width(), fontMetrics().horizontalAdvance(text()) + 2 * padding + menuIndicatorWidth));
        }
        return size;
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        if (!menu()) {
            QToolButton::paintEvent(event);
            return;
        }

        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.text.clear();
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);

        const int padding = Theme::metric("spaceSm");
        const QRect label = rect().adjusted(padding, 0, -menuIndicatorWidth - padding, 0);
        painter.drawItemText(label, Qt::AlignCenter | Qt::TextSingleLine,
                             option.palette, isEnabled(), text(), QPalette::ButtonText);

        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Theme::color("textSecondary"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF center(width() - menuIndicatorWidth / 2.0, height() / 2.0);
        const QPointF chevron[]{center + QPointF(-3, -1), center + QPointF(0, 2), center + QPointF(3, -1)};
        painter.drawPolyline(chevron, 3);
    }
};

namespace {
constexpr int calendarWidth = 760;
constexpr int overviewWidth = 380;
constexpr int calendarRowHeight = 38;
constexpr int daysPerWeek = 7;

QDate periodStart(const JournalPeriodType period, const QDate &date) {
    switch (period) {
        case JournalPeriodType::Daily: return date;
        case JournalPeriodType::Weekly: return date.addDays(1 - date.dayOfWeek());
        case JournalPeriodType::Monthly: return QDate(date.year(), date.month(), 1);
        case JournalPeriodType::Yearly: return QDate(date.year(), 1, 1);
    }
    return date;
}

QString periodName(const JournalPeriodType period) {
    switch (period) {
        case JournalPeriodType::Daily: return "Tägliche Reflexion";
        case JournalPeriodType::Weekly: return "Wöchentliche Reflexion";
        case JournalPeriodType::Monthly: return "Monatliche Reflexion";
        case JournalPeriodType::Yearly: return "Jährliche Reflexion";
    }
    return {};
}

QString periodDateLabel(const JournalPeriodType period, const QDate &date) {
    const auto &locale = germanUiLocale();
    switch (period) {
        case JournalPeriodType::Daily:
            return locale.toString(date, "dddd, d. MMMM yyyy");
        case JournalPeriodType::Weekly: {
            const QDate monday = periodStart(period, date);
            int weekYear;
            const int week = date.weekNumber(&weekYear);
            return QString("KW %1/%2 · %3–%4").arg(week).arg(weekYear)
                .arg(locale.toString(monday, "dd.MM."), locale.toString(monday.addDays(6), "dd.MM."));
        }
        case JournalPeriodType::Monthly:
            return locale.toString(date, "MMMM yyyy");
        case JournalPeriodType::Yearly:
            return locale.toString(date, "yyyy");
    }
    return {};
}

QToolButton *actionButton(const Icons::Resource &icon, const QString &label, QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setIcon(Icons::get(icon, Theme::color("textSecondary")));
    button->setIconSize(Theme::iconSize("iconStandard"));
    const int size = Theme::metric("spaceXl");
    button->setFixedSize(size, size);
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet(Theme::style(R"(
        QToolButton {
            background: transparent;
            border: ${borderWidth}px solid transparent;
            border-radius: ${radiusMd}px;
            padding: 0;
        }
        QToolButton:enabled:hover { background: ${stateHover}; }
        QToolButton:enabled:pressed { background: ${statePressed}; }
        QToolButton:focus { border-color: ${borderFocus}; }
    )"));
    return button;
}

bool needsDictationSpace(QChar left, QChar right) {
    return !left.isNull() && !right.isNull() && !left.isSpace() && !right.isSpace()
        && !QStringLiteral("([{„«").contains(left)
        && !QStringLiteral(".,;:!?…)]}“»").contains(right);
}

void insertDictation(QPlainTextEdit &input, const QString &transcript) {
    auto text = transcript.trimmed();
    if (text.isEmpty()) {
        return;
    }

    auto cursor = input.textCursor();
    cursor.clearSelection();
    const int position = cursor.position();
    auto *document = input.document();
    if (position > 0 && needsDictationSpace(document->characterAt(position - 1), text.front())) {
        text.prepend(' ');
    }
    if (needsDictationSpace(text.back(), document->characterAt(position))) {
        text.append(' ');
    }
    cursor.insertText(text);
    input.setTextCursor(cursor);
}

QToolButton *addAnswerButton(const QString &text, QWidget *parent) {
    auto *add = new QToolButton(parent);
    add->setText(text);
    add->setCursor(Qt::PointingHandCursor);
    add->setFocusPolicy(Qt::StrongFocus);
    add->setStyleSheet(Theme::style(R"(
        QToolButton {
            color: ${textSecondary};
            background: transparent;
            border: ${borderWidth}px solid transparent;
            padding: ${spaceTight}px ${spaceXs}px;
            font-size: ${fontBody}px;
        }
        QToolButton:hover { color: ${textPrimary}; background: ${stateHover}; }
        QToolButton:focus { border-color: ${borderFocus}; }
    )"));
    return add;
}

QLabel *journalLabel(const QString &text, const int fontSize, const QFont::Weight weight, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style("color: ${textPrimary};"));
    auto policy = label->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    label->setSizePolicy(policy);
    auto font = label->font();
    font.setPixelSize(fontSize);
    font.setWeight(weight);
    label->setFont(font);
    return label;
}

void prepareScroll(QScrollArea &scroll) {
    scroll.setFrameShape(QFrame::NoFrame);
    scroll.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll.setWidgetResizable(true);
    scroll.setStyleSheet(Theme::style(R"(
        QScrollArea { background: transparent; }
        QScrollBar:vertical { width: 8px; background: transparent; }
        QScrollBar::handle:vertical {
            margin: 0 2px;
            min-height: ${scrollbarHandleMinHeight}px;
            border-radius: 2px;
            background: ${borderControl};
        }
        QScrollBar::handle:vertical:hover { background: ${textDisabled}; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    )"));
    scroll.viewport()->setAutoFillBackground(false);
}

void replaceContent(QScrollArea &scroll, QWidget *content, const bool preservePosition = false) {
    const int position = preservePosition ? scroll.verticalScrollBar()->value() : 0;
    if (auto *old = scroll.takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    scroll.setWidget(content);
    content->setAutoFillBackground(false);
    scroll.verticalScrollBar()->setValue(position);
}

QFrame *journalDivider(QWidget *parent, Qt::Orientation orientation) {
    auto *line = new QFrame(parent);
    line->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    if (orientation == Qt::Vertical) {
        line->setFixedWidth(1);
    } else {
        line->setFixedHeight(1);
    }
    return line;
}

class JournalPromptRow final : public QWidget {
public:
    explicit JournalPromptRow(QWidget *parent)
        : QWidget(parent), actions(new QWidget(this)), opacity(new QGraphicsOpacityEffect(actions)) {
        actions->setGraphicsEffect(opacity);
        opacity->setOpacity(0);
        connect(qApp, &QApplication::focusChanged, this, [this] { updateActions(); });
    }

    QWidget *const actions;

protected:
    void enterEvent(QEnterEvent *event) override {
        QWidget::enterEvent(event);
        hovered = true;
        updateActions();
    }

    void leaveEvent(QEvent *event) override {
        QWidget::leaveEvent(event);
        hovered = false;
        updateActions();
    }

private:
    void updateActions() {
        const auto *focus = QApplication::focusWidget();
        opacity->setOpacity(hovered || (focus && actions->isAncestorOf(focus)) ? 1 : 0);
    }

    QGraphicsOpacityEffect *const opacity;
    bool hovered = false;
};

}

JournalView::JournalView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), selectedDate(QDate::currentDate()),
      visibleMonth(periodStart(JournalPeriodType::Monthly, selectedDate)),
      overview(new QScrollArea(this)), scroll(new QScrollArea(this)) {
    setObjectName("journalView");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(R"(
        QWidget#journalView { background: ${surfaceBase}; }
        QWidget#journalCalendar { background: ${surfaceRaised}; }
    )"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *calendarBand = new QWidget(this);
    calendarBand->setObjectName("journalCalendar");
    calendarBand->setAttribute(Qt::WA_StyledBackground);
    auto *calendarBandLayout = new QHBoxLayout(calendarBand);
    const int inset = Theme::metric("spaceMd");
    calendarBandLayout->setContentsMargins(inset, inset, inset, inset);
    calendarBandLayout->setSpacing(0);
    auto *calendar = new QWidget(calendarBand);
    calendar->setMaximumWidth(calendarWidth);
    calendarBandLayout->addStretch();
    calendarBandLayout->addWidget(calendar, 1);
    calendarBandLayout->addStretch();
    auto *calendarLayout = new QVBoxLayout(calendar);
    calendarLayout->setContentsMargins(0, 0, 0, 0);
    calendarLayout->setSpacing(Theme::metric("spaceSm"));
    auto *navigation = new QHBoxLayout;
    navigation->setSpacing(Theme::metric("spaceXs"));
    auto *previous = actionButton(Icons::ChevronLeft, "Vorheriger Monat", calendar);
    auto *next = actionButton(Icons::ChevronRight, "Nächster Monat", calendar);
    previous->setFixedSize(calendarRowHeight, calendarRowHeight);
    next->setFixedSize(calendarRowHeight, calendarRowHeight);
    monthButton = new JournalCalendarButton(calendar);
    yearButton = new JournalCalendarButton(calendar);
    for (auto *button : {monthButton, yearButton}) {
        button->setFixedHeight(44);
        button->setPopupMode(QToolButton::MenuButtonPopup);
    }
    navigation->addWidget(previous);
    navigation->addStretch(1);
    navigation->addWidget(monthButton, 3);
    navigation->addWidget(yearButton, 2);
    navigation->addStretch(1);
    navigation->addWidget(next);
    calendarLayout->addLayout(navigation);

    auto *months = new QMenu(monthButton);
    for (int month = 1; month <= 12; ++month) {
        months->addAction(germanUiLocale().standaloneMonthName(month), this, [this, month] {
            selectPeriod(JournalPeriodType::Monthly, QDate(visibleMonth.year(), month, 1));
        });
    }
    monthButton->setMenu(months);
    auto *years = new QMenu(yearButton);
    yearButton->setMenu(years);
    connect(years, &QMenu::aboutToShow, this, [this, years] {
        years->clear();
        const int current = visibleMonth.year();
        for (int year = qMax(1, current - 3); year <= qMin(9999, current + 3); ++year) {
            years->addAction(QString::number(year), this, [this, year] {
                selectPeriod(JournalPeriodType::Yearly, QDate(year, visibleMonth.month(), 1));
            });
        }
        years->addSeparator();
        years->addAction("Anderes Jahr …", this, [this, current] {
            bool accepted = false;
            const int year = QInputDialog::getInt(this, "Jahr auswählen", "Jahr", current, 1, 9999, 1, &accepted);
            if (accepted) {
                selectPeriod(JournalPeriodType::Yearly, QDate(year, visibleMonth.month(), 1));
            }
        });
    });
    connect(previous, &QToolButton::clicked, this, [this] {
        selectPeriod(JournalPeriodType::Monthly, visibleMonth.addMonths(-1));
    });
    connect(next, &QToolButton::clicked, this, [this] {
        selectPeriod(JournalPeriodType::Monthly, visibleMonth.addMonths(1));
    });
    connect(monthButton, &QToolButton::clicked, this, [this] {
        selectPeriod(JournalPeriodType::Monthly, visibleMonth);
    });
    connect(yearButton, &QToolButton::clicked, this, [this] {
        selectPeriod(JournalPeriodType::Yearly, visibleMonth);
    });

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(Theme::metric("spaceSm"));
    grid->setVerticalSpacing(Theme::metric("spaceTight"));
    grid->addWidget(journalDivider(calendar, Qt::Vertical), 0, 1, static_cast<int>(weekButtons.size()) + 1, 1);
    grid->setColumnMinimumWidth(0, 38);
    for (int columnIndex = 0; columnIndex <= daysPerWeek; ++columnIndex) {
        auto *label = new QLabel(columnIndex == 0 ? QStringLiteral("KW")
            : germanUiLocale().dayName(columnIndex, QLocale::ShortFormat), calendar);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontBody}px;"));
        const int gridColumn = columnIndex == 0 ? 0 : columnIndex + 1;
        grid->addWidget(label, 0, gridColumn);
        if (columnIndex != 0) {
            grid->setColumnStretch(gridColumn, 1);
        }
    }
    for (int week = 0; week < static_cast<int>(weekButtons.size()); ++week) {
        auto *button = new JournalCalendarButton(calendar);
        button->setFixedHeight(calendarRowHeight);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        weekButtons[week] = button;
        grid->setRowMinimumHeight(week + 1, button->height());
        grid->addWidget(button, week + 1, 0);
        connect(button, &QToolButton::clicked, this, [this, week] {
            const QDate monday = periodStart(JournalPeriodType::Weekly, visibleMonth).addDays(week * daysPerWeek);
            selectPeriod(JournalPeriodType::Weekly, std::max(monday, visibleMonth));
        });
        for (int day = 0; day < daysPerWeek; ++day) {
            const int index = week * daysPerWeek + day;
            auto *dayButton = new JournalCalendarButton(calendar);
            dayButton->setFixedHeight(calendarRowHeight);
            dayButton->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            dayButtons[index] = dayButton;
            grid->addWidget(dayButton, week + 1, day + 2);
            connect(dayButton, &QToolButton::clicked, this, [this, index] {
                selectPeriod(JournalPeriodType::Daily,
                             periodStart(JournalPeriodType::Weekly, visibleMonth).addDays(index));
            });
        }
    }
    calendarLayout->addLayout(grid);
    layout->addWidget(calendarBand);
    layout->addWidget(journalDivider(this, Qt::Horizontal));

    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    layout->addLayout(body, 1);
    prepareScroll(*scroll);
    body->addWidget(scroll, 3);
    body->addWidget(journalDivider(this, Qt::Vertical));

    auto *overviewPanel = new QWidget(this);
    overviewPanel->setMaximumWidth(overviewWidth);
    auto *overviewLayout = new QVBoxLayout(overviewPanel);
    const int sidebarInset = Theme::metric("spaceLg");
    overviewLayout->setContentsMargins(sidebarInset, sidebarInset, inset, 0);
    overviewLayout->setSpacing(inset);
    overviewLayout->addWidget(journalLabel("Reflexionsverlauf", Theme::metric("fontTitle"), QFont::DemiBold, overviewPanel));
    prepareScroll(*overview);
    overviewLayout->addWidget(overview, 1);
    body->addWidget(overviewPanel, 1);

    updateCalendar();
    renderOverview();
    renderReflection();
    connect(&apiClient, &ApiClient::journalEntriesChanged, this, &JournalView::refresh);
    connect(&apiClient, &ApiClient::journalPromptAppearanceChanged, this, &JournalView::refresh);
}

QString JournalView::Progress::text() const {
    return QString("%1/%2").arg(answered).arg(total);
}

void JournalView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        updateCalendar();
        refresh();
    }
}

void JournalView::selectPeriod(const JournalPeriodType period, const QDate &date) {
    if (!date.isValid() || date.year() < 1 || date.year() > 9999) {
        return;
    }
    const QDate month = periodStart(JournalPeriodType::Monthly, date);
    const bool monthChanged = visibleMonth != month;
    if (!monthChanged && period == selectedPeriod && periodStart(period, date) == periodStart(period, selectedDate)) {
        return;
    }
    if (!discardEntryEditor()) {
        return;
    }
    selectedPeriod = period;
    selectedDate = date;
    if (monthChanged) {
        visibleMonth = month;
        monthData.reset();
        overview->verticalScrollBar()->setValue(0);
        renderOverview();
    }
    scroll->verticalScrollBar()->setValue(0);
    updateCalendar();
    renderReflection();
    if (monthChanged || refreshAfterEditing) {
        refresh();
    }
}

void JournalView::refresh() {
    if (entryEditor) {
        refreshAfterEditing = true;
        return;
    }
    refreshAfterEditing = false;
    apiClient.getJournalMonth(visibleMonth, *this, [this, request = ++requestId](JournalMonth data) {
        if (request != requestId) {
            return;
        }
        if (entryEditor) {
            refreshAfterEditing = true;
            return;
        }
        monthData = std::move(data);
        updateCalendar();
        renderOverview();
        renderReflection();
    });
}

const JournalEntry *JournalView::answerFor(const JournalPrompt &prompt, const QDate &date) const {
    const QDate start = periodStart(prompt.periodType, date);
    const auto found = std::ranges::find_if(monthData->entries, [&prompt, &start](const JournalEntry &entry) {
        return entry.promptId == prompt.id && periodStart(prompt.periodType, entry.date) == start;
    });
    return found == monthData->entries.end() ? nullptr : &*found;
}

JournalView::Progress JournalView::progressFor(const JournalPeriodType period, const QDate &date) const {
    Progress progress;
    if (monthData) {
        for (const auto &prompt : monthData->prompts) {
            if (prompt.periodType == period) {
                ++progress.total;
                progress.answered += answerFor(prompt, date) != nullptr;
            }
        }
    }
    return progress;
}

void JournalView::updatePeriodButton(JournalCalendarButton &button, const JournalPeriodType period,
                                     const QDate &date, const QString &title, const bool today) {
    const Progress progress = progressFor(period, date);
    const QString count = monthData ? progress.text() + " Fragen beantwortet"
                                    : QStringLiteral("Fortschritt wird geladen …");
    button.setText(title);
    QString name = periodDateLabel(period, date);
    if (today) {
        name += " · Heute";
    }
    button.setAccessibleName(name + " · " + count);
    button.setToolTip(name + '\n' + count);
    const bool selected = period == selectedPeriod && periodStart(period, date) == periodStart(period, selectedDate);
    const bool week = period == JournalPeriodType::Weekly;
    const QString background = selected ? Theme::value("stateSelected") : QStringLiteral("transparent");
    const QString hover = selected ? background : Theme::value("stateHover");
    const char *textColor = today ? "accent" : week && !selected ? "statusIdle" : "textSecondary";
    if (progress.answered > 0) {
        textColor = progress.answered == progress.total ? "textPrimary" : "statusInProgress";
    }
    const QString border = today ? Theme::value("accent") : QStringLiteral("transparent");
    const int fontSize = Theme::metric(week ? "fontBody" : button.menu() ? "fontHeading" : "fontTitle");
    const QString weight = Theme::value(week || selected ? "fontWeightEmphasis" : "fontWeightMedium");
    button.setAccessibleDescription(selected ? "Ausgewählt" : QString());
    button.setStyleSheet(Theme::style(R"(
        QToolButton {
            background: %1;
            color: %2;
            border: ${borderWidth}px solid %3;
            border-radius: ${radiusLg}px;
            font-size: %4px;
            font-weight: %5;
            padding: 0;
        }
        QToolButton:hover { background: %6; }
        QToolButton:focus { border-color: ${borderFocus}; }
        QToolButton::menu-button {
            subcontrol-origin: border;
            subcontrol-position: center right;
            width: %7px;
            border: none;
            background: transparent;
        }
        QToolButton::menu-arrow { image: none; }
    )").arg(background, Theme::value(textColor), border).arg(fontSize)
       .arg(weight, hover).arg(JournalCalendarButton::menuIndicatorWidth));
}

void JournalView::updateCalendar() {
    updatePeriodButton(*monthButton, JournalPeriodType::Monthly, visibleMonth,
                       germanUiLocale().standaloneMonthName(visibleMonth.month()));
    updatePeriodButton(*yearButton, JournalPeriodType::Yearly, visibleMonth, QString::number(visibleMonth.year()));

    const QDate firstCell = periodStart(JournalPeriodType::Weekly, visibleMonth);
    const QDate nextMonth = visibleMonth.addMonths(1);
    const QDate today = QDate::currentDate();
    for (int week = 0; week < static_cast<int>(weekButtons.size()); ++week) {
        const QDate monday = firstCell.addDays(week * daysPerWeek);
        auto &weekButton = *weekButtons[week];
        weekButton.setVisible(monday < nextMonth);
        if (monday < nextMonth) {
            updatePeriodButton(weekButton, JournalPeriodType::Weekly, monday, QString::number(monday.weekNumber()));
        }
        for (int day = 0; day < daysPerWeek; ++day) {
            const QDate date = monday.addDays(day);
            auto &button = *dayButtons[week * daysPerWeek + day];
            const bool inMonth = date >= visibleMonth && date < nextMonth;
            button.setVisible(inMonth);
            if (inMonth) {
                updatePeriodButton(button, JournalPeriodType::Daily, date, QString::number(date.day()), date == today);
            }
        }
    }
}

void JournalView::renderOverview() {
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, Theme::metric("spaceSm"), Theme::metric("spaceLg"));
    layout->setSpacing(Theme::metric("spaceTight"));

    if (monthData) {
        const QDate lastDay = visibleMonth.addDays(visibleMonth.daysInMonth() - 1);
        for (QDate date = lastDay; date >= visibleMonth; date = date.addDays(-1)) {
            renderOverviewGroup(*layout, JournalPeriodType::Daily, date);
        }
        const QDate firstWeek = periodStart(JournalPeriodType::Weekly, visibleMonth);
        for (QDate date = periodStart(JournalPeriodType::Weekly, lastDay); date >= firstWeek; date = date.addDays(-7)) {
            renderOverviewGroup(*layout, JournalPeriodType::Weekly, date);
        }
        renderOverviewGroup(*layout, JournalPeriodType::Monthly, visibleMonth);
        renderOverviewGroup(*layout, JournalPeriodType::Yearly, visibleMonth);
    }
    if (layout->count() == 0) {
        auto *message = journalLabel(monthData ? "Für diesen Monat liegen noch keine Antworten vor." : "Tagebuch wird geladen …",
                                     Theme::metric("fontBody"), QFont::Normal, content);
        message->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout->addWidget(message);
    }
    layout->addStretch();
    replaceContent(*overview, content, true);
}

void JournalView::renderOverviewGroup(QVBoxLayout &layout, const JournalPeriodType period, const QDate &date) {
    QLabel *heading = nullptr;
    auto *parent = layout.parentWidget();
    for (const auto &prompt : monthData->prompts) {
        if (prompt.periodType != period) {
            continue;
        }
        const JournalEntry *answer = answerFor(prompt, date);
        if (!answer) {
            continue;
        }
        if (!heading) {
            if (layout.count() > 0) {
                layout.addSpacing(Theme::metric("spaceLg"));
            }
            const QString title = periodDateLabel(period, date);
            heading = journalLabel({}, Theme::metric("fontBody"), QFont::DemiBold, parent);
            heading->setTextFormat(Qt::RichText);
            heading->setText(QStringLiteral("<a href=\"period\" style=\"color: %1;\">%2</a>")
                                 .arg(Theme::value("accent"), title.toHtmlEscaped()));
            heading->setAccessibleName(title);
            heading->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
            connect(heading, &QLabel::linkActivated, this, [this, period, date] {
                selectPeriod(period, std::max(date, visibleMonth));
            });
            layout.addWidget(heading);
            layout.addSpacing(Theme::metric("spaceXs"));
        } else {
            layout.addSpacing(Theme::metric("spaceXs"));
        }
        auto *question = journalLabel(prompt.title, Theme::metric("fontBody"), QFont::DemiBold, parent);
        layout.addWidget(question);
        auto *text = journalLabel(answer->content, Theme::metric("fontBody"), QFont::Normal, parent);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout.addWidget(text);
        renderEntryRelations(layout, *answer);
        setAnswerContextMenu(*text, answer->id, prompt.title);
    }
}

void JournalView::renderReflection() {
    auto *content = new QWidget;
    auto *band = new QHBoxLayout(content);
    band->setContentsMargins(0, 0, 0, 0);
    auto *readingColumn = new QWidget(content);
    readingColumn->setMaximumWidth(860);
    band->addStretch();
    band->addWidget(readingColumn, 1);
    band->addStretch();

    auto *layout = new QVBoxLayout(readingColumn);
    const int inset = Theme::metric("spaceXl");
    layout->setContentsMargins(inset, Theme::metric("spaceLg"), inset, Theme::metric("spaceXl"));
    layout->setSpacing(0);
    auto *type = journalLabel(periodName(selectedPeriod), Theme::metric("fontCaption"), QFont::Medium, readingColumn);
    type->setStyleSheet(Theme::style("color: ${textSecondary};"));
    layout->addWidget(type);
    const QString date = periodDateLabel(selectedPeriod, selectedDate);
    layout->addWidget(journalLabel(date, Theme::metric("fontDocumentTitle"), QFont::DemiBold, readingColumn));
    auto *progress = journalLabel(monthData ? progressFor(selectedPeriod, selectedDate).text() + " beantwortet"
                                           : "Tagebuch wird geladen …",
                                  Theme::metric("fontBody"), QFont::Normal, readingColumn);
    progress->setStyleSheet(Theme::style("color: ${textSecondary};"));
    layout->addWidget(progress);

    if (monthData) {
        layout->addSpacing(Theme::metric("spaceXl"));
        auto *questions = new QVBoxLayout;
        questions->setSpacing(Theme::metric("spaceXl"));
        layout->addLayout(questions);
        for (const auto &prompt : monthData->prompts) {
            if (prompt.periodType == selectedPeriod) {
                renderPrompt(*questions, prompt, answerFor(prompt, selectedDate));
            }
        }
    }
    layout->addStretch();
    replaceContent(*scroll, content, true);
}

void JournalView::renderPrompt(QVBoxLayout &layout, const JournalPrompt &prompt, const JournalEntry *entry) {
    auto *row = new JournalPromptRow(layout.parentWidget());
    auto *rowLayout = new QHBoxLayout(row);
    const int gap = Theme::metric("spaceXs");
    rowLayout->setContentsMargins(0, 0, 0, 0);

    auto *content = new QVBoxLayout;
    content->setSpacing(gap);
    rowLayout->addLayout(content, 1);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(Theme::metric("spaceSm"));
    content->addLayout(heading);

    const QPixmap icon = prompt.icon.rendered().pixmap(Theme::iconSize("iconSmall"), row->devicePixelRatioF());
    if (!icon.isNull()) {
        auto *iconLabel = new QLabel(row);
        iconLabel->setPixmap(icon);
        heading->addWidget(iconLabel, 0, Qt::AlignVCenter);
    }
    auto *question = journalLabel(prompt.title, Theme::metric("fontSection"), QFont::DemiBold, row);
    heading->addWidget(question, 1);

    auto *actions = new QHBoxLayout(row->actions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(gap);
    heading->addWidget(row->actions);

    auto *answerLayout = new QVBoxLayout;
    answerLayout->setSpacing(gap);
    content->addLayout(answerLayout);
    auto *menu = new QMenu(row);
    if (entry) {
        auto *answer = journalLabel(entry->content, Theme::metric("fontDocumentReading"), QFont::Normal, row);
        answer->setTextInteractionFlags(Qt::TextSelectableByMouse);
        answer->setStyleSheet(Theme::style("color: ${textSecondary};"));
        answerLayout->addWidget(answer);
        if (prompt.periodType == JournalPeriodType::Daily) {
            renderVariant(*answerLayout, *entry, "en", "Englisch", entry->contentEn);
            renderVariant(*answerLayout, *entry, "tr", "Türkisch", entry->contentTr);
        }
        renderEntryRelations(*answerLayout, *entry);
        addEntryRelationsAction(*menu, entry->id, prompt.title);
        setAnswerContextMenu(*answer, entry->id, prompt.title);

        auto *edit = actionButton(Icons::Edit, "Antwort bearbeiten", row->actions);
        actions->addWidget(edit);
        connect(edit, &QToolButton::clicked, this, [this, answerLayout, answer, edit, entry = *entry] {
            editEntry(*answerLayout, answer, *edit, entry);
        });
        auto *remove = actionButton(Icons::Delete, "Antwort löschen", row->actions);
        actions->addWidget(remove);
        connect(remove, &QToolButton::clicked, this, [this, id = entry->id] { deleteEntry(id); });
    } else {
        auto *add = addAnswerButton("Antwort hinzufügen", row);
        answerLayout->addWidget(add, 0, Qt::AlignLeft);
        connect(add, &QToolButton::clicked, this, [this, answerLayout, add, id = prompt.id] {
            editEntry(*answerLayout, add, *add, {.promptId = id, .date = selectedDate});
        });
    }

    auto *appearance = actionButton(Icons::Options, "Darstellung bearbeiten", row->actions);
    actions->addWidget(appearance);
    connect(appearance, &QToolButton::clicked, this, [this, prompt] { editPromptAppearance(prompt); });

    row->setContextMenuPolicy(Qt::CustomContextMenu);
    menu->addAction(Icons::get(Icons::Edit, Theme::color("textSecondary")), "Darstellung bearbeiten", this,
                    [this, prompt] { editPromptAppearance(prompt); });
    connect(row, &QWidget::customContextMenuRequested, menu, [row, menu](const QPoint &position) {
        menu->popup(row->mapToGlobal(position));
    });

    layout.addWidget(row);
}

void JournalView::renderVariant(QVBoxLayout &layout, const JournalEntry &entry, const QString &language,
                                const QString &name, const QString &text) {
    auto *parent = layout.parentWidget();
    if (text.isEmpty()) {
        auto *add = addAnswerButton(name + " hinzufügen", parent);
        layout.addWidget(add, 0, Qt::AlignLeft);
        connect(add, &QToolButton::clicked, this, [this, &layout, add, entry, language] {
            editEntry(layout, add, *add, entry, language);
        });
        return;
    }

    auto *row = new QWidget(parent);
    auto *variantLayout = new QVBoxLayout(row);
    variantLayout->setContentsMargins(0, 0, 0, 0);
    variantLayout->setSpacing(Theme::metric("spaceTight"));
    auto *heading = new QHBoxLayout;
    heading->setSpacing(Theme::metric("spaceXs"));
    heading->addWidget(journalLabel(name, Theme::metric("fontBody"), QFont::DemiBold, row), 1);
    auto *edit = actionButton(Icons::Edit, name + " bearbeiten", row);
    auto *remove = actionButton(Icons::Delete, name + " entfernen", row);
    heading->addWidget(edit);
    heading->addWidget(remove);
    variantLayout->addLayout(heading);
    auto *answer = journalLabel(text, Theme::metric("fontDocumentReading"), QFont::Normal, row);
    answer->setTextInteractionFlags(Qt::TextSelectableByMouse);
    answer->setStyleSheet(Theme::style("color: ${textSecondary};"));
    variantLayout->addWidget(answer);
    layout.addWidget(row);
    connect(edit, &QToolButton::clicked, this, [this, &layout, row, edit, entry, language] {
        editEntry(layout, row, *edit, entry, language);
    });
    connect(remove, &QToolButton::clicked, this, [this, id = entry.id, language] {
        deleteEntry(id, language);
    });
}

void JournalView::renderEntryRelations(QVBoxLayout &layout, const JournalEntry &entry) {
    for (const auto &relation : entry.relations) {
        layout.addWidget(createRelationLink(apiClient, relation, layout.parentWidget()), 0, Qt::AlignLeft);
    }
}

void JournalView::setAnswerContextMenu(QLabel &answer, const int id, const QString &title) {
    answer.setContextMenuPolicy(Qt::CustomContextMenu);
    auto *menu = new QMenu(&answer);
    auto *copy = menu->addAction("Kopieren", &answer, [&answer] {
        QApplication::clipboard()->setText(answer.selectedText().replace(QChar::ParagraphSeparator, '\n'));
    });
    menu->addAction("Alles auswählen", &answer, [&answer] { answer.setSelection(0, answer.text().size()); });
    menu->addSeparator();
    addEntryRelationsAction(*menu, id, title);
    connect(&answer, &QWidget::customContextMenuRequested, menu, [&answer, menu, copy](const QPoint &position) {
        copy->setEnabled(answer.hasSelectedText());
        menu->popup(answer.mapToGlobal(position));
    });
}

void JournalView::addEntryRelationsAction(QMenu &menu, const int id, const QString &title) {
    menu.addAction(Icons::get(Icons::Link), "Beziehungen verwalten", this, [this, id, title] {
        showRelationsDialog(this, apiClient, RelationSource::JournalEntry, id, title);
    });
}

void JournalView::editPromptAppearance(JournalPrompt prompt) {
    if (!discardEntryEditor()) {
        return;
    }
    if (refreshAfterEditing) {
        refresh();
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Darstellung der Tagebuchfrage bearbeiten");
    auto *form = new QFormLayout(&dialog);
    form->addRow(journalLabel(prompt.title, Theme::metric("fontTitle"), QFont::DemiBold, &dialog));

    auto *iconEditor = new IconAppearanceEditor(apiClient, prompt.icon, &dialog);
    form->addRow("Icon", iconEditor);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);

    if (execDialog(dialog) == QDialog::Accepted) {
        prompt.icon = iconEditor->appearance();
        apiClient.updateJournalPromptAppearance(prompt);
    }
}

void JournalView::editEntry(QVBoxLayout &layout, QWidget *entryRow, QToolButton &trigger, JournalEntry entry,
                            const QString &language) {
    if (entryEditor && entryEditor->trigger == &trigger) {
        entryEditor->input->setFocus();
        scroll->ensureWidgetVisible(entryEditor->panel);
        return;
    }
    if (!discardEntryEditor()) {
        return;
    }

    const bool creating = entry.id == 0;
    auto *panel = new QWidget(layout.parentWidget());
    auto *editorLayout = new QVBoxLayout(panel);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(Theme::metric("spaceSm"));

    const auto &text = language == "en" ? entry.contentEn : language == "tr" ? entry.contentTr : entry.content;
    auto *input = new QPlainTextEdit(text, panel);
    if (language.isEmpty()) {
        input->setAccessibleName(creating ? "Tagebuchantwort schreiben" : "Tagebuchantwort bearbeiten");
        input->setPlaceholderText("Antwort schreiben …");
    } else {
        const QString label = language == "en" ? "Englische Antwort" : "Türkische Antwort";
        input->setAccessibleName(label);
        input->setPlaceholderText(label + " schreiben …");
        editorLayout->addWidget(journalLabel(label, Theme::metric("fontBody"), QFont::DemiBold, panel));
    }
    input->setProperty("formField", true);
    input->setFixedHeight(130);
    input->document()->setModified(false);
    editorLayout->addWidget(input);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(Theme::metric("spaceSm"));
    actions->addStretch();
    auto *dictate = actionButton(Icons::Microphone, "Diktieren", panel);
    actions->addWidget(dictate);
    auto *cancel = new QPushButton("Abbrechen", panel);
    cancel->setProperty("formAction", true);
    actions->addWidget(cancel);
    auto *save = new QPushButton("Speichern", panel);
    save->setProperty("formAction", true);
    save->setProperty("formPrimary", true);
    actions->addWidget(save);
    editorLayout->addLayout(actions);
    panel->setStyleSheet(Theme::style(Theme::formDialog) + Theme::style(R"(
        QPlainTextEdit[formField="true"] {
            border-radius: ${radiusMd}px;
            font-size: ${fontDocumentReading}px;
        }
        QPushButton[formAction="true"] {
            border-radius: ${radiusMd}px;
        }
    )"));

    connect(dictate, &QToolButton::clicked, panel, [this, panel, input] {
        auto *dialog = new DictationDialog(apiClient, panel);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::finished, panel, [dialog, input](int result) {
            if (result == QDialog::Accepted) {
                insertDictation(*input, dialog->transcript());
            }
            input->setFocus();
        });
        dialog->open();
    });
    const auto updateSave = [input, save, dictate] {
        dictate->setEnabled(!input->isReadOnly());
        save->setEnabled(!input->isReadOnly() && !input->toPlainText().trimmed().isEmpty());
    };
    connect(input, &QPlainTextEdit::textChanged, panel, updateSave);
    updateSave();
    connect(cancel, &QPushButton::clicked, panel, [this, &trigger] {
        closeEntryEditor();
        if (trigger.isVisible()) {
            trigger.setFocus();
        }
        if (refreshAfterEditing) {
            refresh();
        }
    });
    connect(save, &QPushButton::clicked, panel,
            [this, panel, input, cancel, updateSave, entry = std::move(entry), language]() mutable {
        const QString content = input->toPlainText();
        input->setReadOnly(true);
        cancel->setEnabled(false);
        updateSave();
        auto finished = [this, panel = QPointer(panel), input, cancel, updateSave](const bool success) {
            if (!panel) {
                return;
            }
            if (success) {
                closeEntryEditor();
            } else {
                input->setReadOnly(false);
                cancel->setEnabled(true);
                updateSave();
                input->setFocus();
            }
        };
        if (language.isEmpty()) {
            entry.content = content;
            apiClient.saveJournalEntry(entry, std::move(finished));
        } else {
            apiClient.saveJournalVariant(entry.id, language, content, std::move(finished));
        }
    });

    entryEditor = {panel, input, entryRow, &trigger};
    layout.insertWidget(entryRow ? layout.indexOf(entryRow) : 0, panel);
    if (entryRow) {
        entryRow->hide();
    }
    panel->show();
    input->setFocus();
    QTimer::singleShot(0, panel, [this, panel] {
        if (panel->isVisible()) {
            scroll->ensureWidgetVisible(panel);
        }
    });
}

bool JournalView::discardEntryEditor() {
    if (!entryEditor) {
        return true;
    }
    if (entryEditor->input->isReadOnly()) {
        return false;
    }
    if (entryEditor->input->document()->isModified() &&
        QMessageBox::question(this, "Entwurf verwerfen", "Diesen Entwurf verwerfen?",
                              QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Discard) {
        entryEditor->input->setFocus();
        return false;
    }
    closeEntryEditor();
    return true;
}

void JournalView::closeEntryEditor() {
    const auto editor = *entryEditor;
    entryEditor.reset();
    editor.panel->hide();
    editor.panel->deleteLater();
    if (editor.entryRow) {
        editor.entryRow->show();
    }
}

void JournalView::deleteEntry(const int id, const QString &language) {
    const QString title = language.isEmpty() ? "Tagebuchantwort löschen" : "Sprachfassung entfernen";
    const QString question = language.isEmpty() ? "Diese Antwort löschen?" : "Diese Sprachfassung entfernen?";
    if (QMessageBox::question(this, title, question,
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes &&
        discardEntryEditor()) {
        if (language.isEmpty()) {
            apiClient.deleteJournalEntry(id);
        } else {
            apiClient.deleteJournalVariant(id, language);
        }
        if (refreshAfterEditing) {
            refresh();
        }
    }
}
