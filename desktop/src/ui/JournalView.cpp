#include "JournalView.h"
#include "WorkspaceManager.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QBuffer>
#include <QColorDialog>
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
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int journalContentWidth = 1000;
constexpr int calendarWidth = 384;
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

QLabel *journalLabel(const QString &text, const int fontSize, const QFont::Weight weight, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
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
    scroll.setStyleSheet(Theme::style(Theme::transparentScrollArea));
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

QToolButton *periodButton(QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    return button;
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

void addColorPicker(QFormLayout &form, QDialog &dialog, const QString &label, QColor &color,
                    const QColor &defaultColor) {
    auto *row = new QHBoxLayout;
    auto *select = new QPushButton(&dialog);
    auto *reset = createRemoveButton(&dialog, label + " zurücksetzen");
    row->addWidget(select, 1);
    row->addWidget(reset);
    form.addRow(label, row);

    const auto update = [select, reset, &color, defaultColor] {
        QPixmap swatch(16, 16);
        swatch.fill(color.isValid() ? color : defaultColor);
        select->setIcon(QIcon(swatch));
        select->setText(color.isValid() ? color.name().toUpper() : "Standard");
        reset->setEnabled(color.isValid());
    };
    QObject::connect(select, &QPushButton::clicked, &dialog, [&dialog, &color, defaultColor, label, update] {
        const QColor selected = QColorDialog::getColor(color.isValid() ? color : defaultColor, &dialog, label);
        if (selected.isValid()) {
            color = selected;
            update();
        }
    });
    QObject::connect(reset, &QToolButton::clicked, &dialog, [&color, update] {
        color = QColor();
        update();
    });
    update();
}

}

JournalView::JournalView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), selectedDate(QDate::currentDate()),
      visibleMonth(periodStart(JournalPeriodType::Monthly, selectedDate)),
      overview(new QScrollArea(this)), scroll(new QScrollArea(this)) {
    auto *band = new QHBoxLayout(this);
    band->setContentsMargins(0, 0, 0, 0);
    auto *column = new QWidget(this);
    column->setMaximumWidth(journalContentWidth);
    band->addStretch();
    band->addWidget(column, 1);
    band->addStretch();

    auto *layout = new QVBoxLayout(column);
    const int margin = Theme::metric("spaceMd");
    layout->setContentsMargins(margin, margin, margin, 0);
    layout->setSpacing(Theme::metric("spaceLg"));
    auto *upper = new QWidget(column);
    auto *upperLayout = new QHBoxLayout(upper);
    upperLayout->setContentsMargins(0, 0, 0, 0);
    upperLayout->setSpacing(margin);
    const QString paneStyle = Theme::style(R"(
        QFrame#journalPane {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusLg}px;
        }
    )");

    auto *overviewPanel = new QFrame(upper);
    overviewPanel->setObjectName("journalPane");
    overviewPanel->setStyleSheet(paneStyle);
    auto *overviewLayout = new QVBoxLayout(overviewPanel);
    overviewLayout->setContentsMargins(margin, margin, margin, margin);
    overviewLayout->setSpacing(Theme::metric("spaceSm"));
    auto *overviewTitle = journalLabel("Reflexionsübersicht", Theme::metric("fontTitle"), QFont::DemiBold, overviewPanel);
    overviewLayout->addWidget(overviewTitle);
    prepareScroll(*overview);
    overviewLayout->addWidget(overview, 1);
    upperLayout->addWidget(overviewPanel, 1);

    auto *calendar = new QFrame(upper);
    calendar->setObjectName("journalPane");
    calendar->setStyleSheet(paneStyle);
    calendar->setFixedWidth(calendarWidth);
    auto *calendarLayout = new QVBoxLayout(calendar);
    const int inset = Theme::metric("spaceSm");
    calendarLayout->setContentsMargins(inset, inset, inset, inset);
    calendarLayout->setSpacing(inset);
    auto *navigation = new QHBoxLayout;
    navigation->setSpacing(Theme::metric("spaceXs"));
    auto *previous = actionButton(Icons::ChevronLeft, "Vorheriger Monat", calendar);
    auto *next = actionButton(Icons::ChevronRight, "Nächster Monat", calendar);
    monthButton = periodButton(calendar);
    yearButton = periodButton(calendar);
    for (auto *button : {monthButton, yearButton}) {
        button->setFixedHeight(28);
        button->setPopupMode(QToolButton::MenuButtonPopup);
    }
    navigation->addWidget(previous);
    navigation->addWidget(monthButton, 3);
    navigation->addWidget(yearButton, 2);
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
    grid->setSpacing(Theme::metric("spaceTight"));
    for (int columnIndex = 0; columnIndex <= daysPerWeek; ++columnIndex) {
        auto *label = new QLabel(columnIndex == 0 ? QStringLiteral("KW")
            : germanUiLocale().dayName(columnIndex, QLocale::ShortFormat), calendar);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
        grid->addWidget(label, 0, columnIndex);
        grid->setColumnStretch(columnIndex, 1);
    }
    for (int week = 0; week < static_cast<int>(weekButtons.size()); ++week) {
        auto *button = periodButton(calendar);
        button->setFixedHeight(34);
        weekButtons[week] = button;
        grid->setRowMinimumHeight(week + 1, button->height());
        grid->addWidget(button, week + 1, 0);
        connect(button, &QToolButton::clicked, this, [this, week] {
            const QDate monday = periodStart(JournalPeriodType::Weekly, visibleMonth).addDays(week * daysPerWeek);
            selectPeriod(JournalPeriodType::Weekly, std::max(monday, visibleMonth));
        });
        for (int day = 0; day < daysPerWeek; ++day) {
            const int index = week * daysPerWeek + day;
            auto *dayButton = periodButton(calendar);
            dayButton->setFixedHeight(34);
            dayButtons[index] = dayButton;
            grid->addWidget(dayButton, week + 1, day + 1);
            connect(dayButton, &QToolButton::clicked, this, [this, index] {
                selectPeriod(JournalPeriodType::Daily,
                             periodStart(JournalPeriodType::Weekly, visibleMonth).addDays(index));
            });
        }
    }
    calendarLayout->addLayout(grid);
    upperLayout->addWidget(calendar);
    upper->setFixedHeight(calendar->sizeHint().height());
    layout->addWidget(upper);
    prepareScroll(*scroll);
    layout->addWidget(scroll, 1);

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

void JournalView::updatePeriodButton(QToolButton &button, const JournalPeriodType period, const QDate &date,
                                     const QString &title, const bool stacked, const bool today) {
    const Progress progress = progressFor(period, date);
    const QString count = monthData ? progress.text() : QStringLiteral("–");
    button.setText(title + (stacked ? "\n" : "   ") + count);
    QString name = periodDateLabel(period, date) + " · " + count;
    if (today) {
        name += " · Heute";
    }
    button.setAccessibleName(name);
    button.setToolTip(name);

    const bool selected = period == selectedPeriod && periodStart(period, date) == periodStart(period, selectedDate);
    const char *background = selected ? "stateSelected" : today ? "calendarTodaySurface" : "surfaceBase";
    const char *border = today ? "accent" : selected ? "borderFocus" : "borderSubtle";
    const char *text = progress.answered == 0 ? (selected || today ? "textPrimary" : "textSecondary")
        : progress.answered == progress.total ? "statusCompleted" : "statusInProgress";
    button.setAccessibleDescription(selected ? "Ausgewählt" : QString());
    button.setStyleSheet(Theme::style(R"(
        QToolButton {
            background: %1;
            color: %2;
            border: ${borderWidth}px solid %3;
            border-radius: ${radiusMd}px;
            font-size: ${fontCaption}px;
            font-weight: ${fontWeightMedium};
            padding: 0;
        }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:focus { border-color: ${textPrimary}; }
    )").arg(Theme::value(background), Theme::value(text), Theme::value(border)));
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
            updatePeriodButton(weekButton, JournalPeriodType::Weekly, monday, QString::number(monday.weekNumber()), true);
        }
        for (int day = 0; day < daysPerWeek; ++day) {
            const QDate date = monday.addDays(day);
            auto &button = *dayButtons[week * daysPerWeek + day];
            const bool inMonth = date >= visibleMonth && date < nextMonth;
            button.setVisible(inMonth);
            if (inMonth) {
                updatePeriodButton(button, JournalPeriodType::Daily, date, QString::number(date.day()), true, date == today);
            }
        }
    }
}

void JournalView::renderOverview() {
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, Theme::metric("spaceXs"), 0);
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
                layout.addSpacing(Theme::metric("spaceSm"));
            }
            heading = journalLabel(periodDateLabel(period, date), Theme::metric("fontCaption"), QFont::DemiBold, parent);
            heading->setStyleSheet(Theme::style("color: ${accent};"));
            layout.addWidget(heading);
        } else {
            layout.addSpacing(Theme::metric("spaceXs"));
        }
        auto *question = journalLabel(prompt.title, Theme::metric("fontBody"), QFont::DemiBold, parent);
        layout.addWidget(question);
        auto *text = journalLabel(answer->content, Theme::metric("fontBody"), QFont::Normal, parent);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout.addWidget(text);
    }
}

void JournalView::renderReflection() {
    auto *content = new QWidget;
    auto *band = new QHBoxLayout(content);
    band->setContentsMargins(0, 0, 0, 0);
    auto *readingColumn = new QWidget(content);
    readingColumn->setMaximumWidth(740);
    band->addStretch();
    band->addWidget(readingColumn, 1);
    band->addStretch();

    auto *layout = new QVBoxLayout(readingColumn);
    const int inset = Theme::metric("spaceLg");
    layout->setContentsMargins(inset, Theme::metric("spaceSm"), inset, Theme::metric("spaceXl"));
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
    rowLayout->setSpacing(Theme::metric("spaceSm"));
    auto *accent = new QFrame(row);
    accent->setFixedWidth(Theme::metric("accentBorderWidth"));
    if (prompt.backgroundColor.isValid()) {
        accent->setStyleSheet(QString("background: %1;").arg(prompt.backgroundColor.name()));
    }
    rowLayout->addWidget(accent);

    auto *content = new QVBoxLayout;
    content->setSpacing(gap);
    rowLayout->addLayout(content, 1);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(Theme::metric("spaceSm"));
    content->addLayout(heading);

    QPixmap icon;
    if (!prompt.icon.isEmpty() && icon.loadFromData(prompt.icon, "PNG")) {
        auto *iconLabel = new QLabel(row);
        iconLabel->setPixmap(icon.scaled(Theme::iconSize("iconSmall"), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        heading->addWidget(iconLabel, 0, Qt::AlignVCenter);
    }
    auto *question = journalLabel(prompt.title, Theme::metric("fontSection"), QFont::DemiBold, row);
    const QColor questionColor = prompt.promptTextColor.isValid() ? prompt.promptTextColor : Theme::color("textPrimary");
    question->setStyleSheet(QString("color: %1;").arg(questionColor.name()));
    heading->addWidget(question, 1);

    auto *actions = new QHBoxLayout(row->actions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(gap);
    heading->addWidget(row->actions);

    auto *answerLayout = new QVBoxLayout;
    answerLayout->setSpacing(gap);
    content->addLayout(answerLayout);
    if (entry) {
        auto *answer = journalLabel(entry->content, Theme::metric("fontDocumentReading"), QFont::Normal, row);
        answer->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const QColor answerColor = prompt.entryTextColor.isValid() ? prompt.entryTextColor : Theme::color("textSecondary");
        answer->setStyleSheet(QString("color: %1;").arg(answerColor.name()));
        answerLayout->addWidget(answer);

        auto *edit = actionButton(Icons::Edit, "Antwort bearbeiten", row->actions);
        actions->addWidget(edit);
        connect(edit, &QToolButton::clicked, this, [this, answerLayout, answer, edit, entry = *entry] {
            editEntry(*answerLayout, answer, *edit, entry);
        });
        auto *remove = actionButton(Icons::Delete, "Antwort löschen", row->actions);
        actions->addWidget(remove);
        connect(remove, &QToolButton::clicked, this, [this, id = entry->id] { deleteEntry(id); });
    } else {
        auto *add = new QToolButton(row);
        add->setText("Antwort hinzufügen");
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
        answerLayout->addWidget(add, 0, Qt::AlignLeft);
        connect(add, &QToolButton::clicked, this, [this, answerLayout, add, id = prompt.id] {
            editEntry(*answerLayout, add, *add, {.promptId = id, .date = selectedDate});
        });
    }

    auto *appearance = actionButton(Icons::Options, "Darstellung bearbeiten", row->actions);
    actions->addWidget(appearance);
    connect(appearance, &QToolButton::clicked, this, [this, prompt] { editPromptAppearance(prompt); });

    row->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *menu = new QMenu(row);
    menu->addAction(Icons::get(Icons::Edit, Theme::color("textSecondary")), "Darstellung bearbeiten", this,
                    [this, prompt] { editPromptAppearance(prompt); });
    connect(row, &QWidget::customContextMenuRequested, menu, [row, menu](const QPoint &position) {
        menu->popup(row->mapToGlobal(position));
    });

    layout.addWidget(row);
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

    auto *iconRow = new QHBoxLayout;
    auto *selectIcon = new QPushButton(&dialog);
    auto *removeIcon = createRemoveButton(&dialog, "Icon entfernen");
    iconRow->addWidget(selectIcon, 1);
    iconRow->addWidget(removeIcon);
    form->addRow("Icon", iconRow);
    const auto updateIcon = [&prompt, selectIcon, removeIcon] {
        QPixmap pixmap;
        if (!prompt.icon.isEmpty()) {
            pixmap.loadFromData(prompt.icon, "PNG");
        }
        selectIcon->setText(prompt.icon.isEmpty() ? "Icon auswählen" : "Icon ersetzen");
        selectIcon->setIcon(QIcon(pixmap));
        removeIcon->setEnabled(!prompt.icon.isEmpty());
    };
    connect(selectIcon, &QPushButton::clicked, &dialog, [&dialog, &prompt, updateIcon] {
        const QString file = showOpenFileDialog(&dialog, "Icon auswählen", {}, "Icons (*.png *.ico)");
        if (file.isEmpty()) {
            return;
        }
        const QPixmap selected(file);
        QByteArray icon;
        QBuffer png(&icon);
        if (selected.isNull() || !png.open(QIODevice::WriteOnly) ||
            !selected.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&png, "PNG")) {
            QMessageBox::warning(&dialog, "Icon auswählen", "Die ausgewählte Datei konnte nicht als Icon geladen werden.");
            return;
        }
        prompt.icon = std::move(icon);
        updateIcon();
    });
    connect(removeIcon, &QToolButton::clicked, &dialog, [&prompt, updateIcon] {
        prompt.icon.clear();
        updateIcon();
    });
    updateIcon();

    addColorPicker(*form, dialog, "Akzentfarbe der Frage", prompt.backgroundColor, Theme::color("borderSubtle"));
    addColorPicker(*form, dialog, "Textfarbe der Frage", prompt.promptTextColor, Theme::color("textPrimary"));
    addColorPicker(*form, dialog, "Textfarbe der Antwort", prompt.entryTextColor, Theme::color("textSecondary"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);

    if (dialog.exec() == QDialog::Accepted) {
        apiClient.updateJournalPromptAppearance(prompt);
    }
}

void JournalView::editEntry(QVBoxLayout &layout, QWidget *entryRow, QToolButton &trigger, JournalEntry entry) {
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

    auto *input = new QPlainTextEdit(entry.content, panel);
    input->setAccessibleName(creating ? "Tagebuchantwort schreiben" : "Tagebuchantwort bearbeiten");
    input->setPlaceholderText("Antwort schreiben …");
    input->setProperty("formField", true);
    input->setFixedHeight(130);
    input->document()->setModified(false);
    editorLayout->addWidget(input);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(Theme::metric("spaceSm"));
    actions->addStretch();
    auto *cancel = new QPushButton("Abbrechen", panel);
    cancel->setProperty("formAction", true);
    actions->addWidget(cancel);
    auto *save = new QPushButton("Speichern", panel);
    save->setProperty("formAction", true);
    save->setProperty("formPrimary", true);
    actions->addWidget(save);
    editorLayout->addLayout(actions);
    panel->setStyleSheet(Theme::style(Theme::formDialog));

    const auto updateSave = [input, save] {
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
    connect(save, &QPushButton::clicked, panel, [this, panel, input, cancel, updateSave, entry = std::move(entry)]() mutable {
        entry.content = input->toPlainText();
        input->setReadOnly(true);
        cancel->setEnabled(false);
        updateSave();
        apiClient.saveJournalEntry(entry, [this, panel = QPointer(panel), input, cancel, updateSave](const bool success) {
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
        });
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

void JournalView::deleteEntry(const int id) {
    if (QMessageBox::question(this, "Tagebuchantwort löschen", "Diese Antwort löschen?",
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes &&
        discardEntryEditor()) {
        apiClient.deleteJournalEntry(id);
        if (refreshAfterEditing) {
            refresh();
        }
    }
}
