#include "JournalView.h"
#include "WorkspaceManager.h"

#include "../api/ApiClient.h"
#include "DateTimePicker.h"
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
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int journalContentWidth = 900;

struct PeriodHeading {
    JournalPeriodType period;
    const char *title;
};
constexpr PeriodHeading periodHeadings[] = {
    {JournalPeriodType::Daily, "Täglich"},
    {JournalPeriodType::Weekly, "Wöchentlich"},
    {JournalPeriodType::Monthly, "Monatlich"},
    {JournalPeriodType::Yearly, "Jährlich"}
};

QString periodDateLabel(const JournalPeriodType period, const QDate &date) {
    const auto &locale = germanUiLocale();
    switch (period) {
        case JournalPeriodType::Daily:
            return locale.toString(date, "d. MMMM");
        case JournalPeriodType::Weekly: {
            const QDate monday = date.addDays(1 - date.dayOfWeek());
            return QString("KW %1 (%2–%3)").arg(date.weekNumber())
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
      dateButton(new DateTimeButton("Tagebuchdatum auswählen", selectedDate.startOfDay(),
                                   this, DateTimeButton::Mode::Date)),
      scroll(new QScrollArea(this)) {
    auto *band = new QHBoxLayout(this);
    band->setContentsMargins(0, 0, 0, 0);
    band->setSpacing(0);
    auto *column = new QWidget(this);
    column->setMaximumWidth(journalContentWidth);
    band->addStretch();
    band->addWidget(column, 1);
    band->addStretch();

    auto *layout = new QVBoxLayout(column);
    const int margin = Theme::metric("spaceMd");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(margin);

    auto *header = new QHBoxLayout;
    auto *previous = actionButton(Icons::ChevronLeft, "Vorheriger Tag", this);
    auto *next = actionButton(Icons::ChevronRight, "Nächster Tag", this);
    auto *today = new QPushButton("Heute", column);
    today->setProperty("formAction", true);
    today->setStyleSheet(Theme::style(Theme::formDialog));
    dateButton->setDateFormat("d. MMMM yyyy");
    dateButton->setStyleSheet(dateButton->styleSheet() + Theme::style(R"(
        QPushButton#dateTimeField {
            font-size: ${fontHeading}px;
            font-weight: ${fontWeightEmphasis};
        }
    )"));
    dateButton->setMarkedDateLoader([this](const QDate &from, const QDate &to, QObject &context, auto received) {
        apiClient.getJournalEntryDates(from, to, context, std::move(received));
    });

    header->addWidget(previous);
    header->addWidget(dateButton);
    header->addWidget(next);
    header->addWidget(today);
    header->addStretch();
    auto *dateNavigation = new QVBoxLayout;
    dateNavigation->setSpacing(Theme::metric("spaceXs"));
    dateNavigation->addLayout(header);
    auto *dateDetails = new QLabel(column);
    dateDetails->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
    dateNavigation->addWidget(dateDetails);
    layout->addLayout(dateNavigation);
    const auto updateDateDetails = [this, dateDetails] {
        dateDetails->setText(QString("%1 · KW %2")
            .arg(germanUiLocale().toString(selectedDate, "dddd")).arg(selectedDate.weekNumber()));
    };
    updateDateDetails();

    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll, 1);

    connect(previous, &QToolButton::clicked, this, [this] {
        dateButton->setDateTime(dateButton->dateTime().date().addDays(-1).startOfDay());
    });
    connect(next, &QToolButton::clicked, this, [this] {
        dateButton->setDateTime(dateButton->dateTime().date().addDays(1).startOfDay());
    });
    connect(today, &QPushButton::clicked, this, [this] {
        dateButton->setDateTime(QDate::currentDate().startOfDay());
    });
    connect(dateButton, &DateTimeButton::dateTimeChanged, this, [this, updateDateDetails] {
        const QDate date = dateButton->dateTime().date();
        if (date == selectedDate) {
            return;
        }
        if (!discardEntryEditor()) {
            const QSignalBlocker blocker(dateButton);
            dateButton->setDateTime(selectedDate.startOfDay());
            return;
        }
        selectedDate = date;
        updateDateDetails();
        clearContent();
        refresh();
    });
    connect(&apiClient, &ApiClient::journalEntriesChanged, this, &JournalView::refresh);
    connect(&apiClient, &ApiClient::journalPromptAppearanceChanged, this, &JournalView::refresh);
}

void JournalView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        refresh();
    }
}

void JournalView::refresh() {
    if (entryEditor) {
        refreshAfterEditing = true;
        return;
    }
    refreshAfterEditing = false;
    apiClient.getJournal(selectedDate, *this, [this, request = ++requestId](JournalDay day) {
        if (request != requestId) {
            return;
        }
        if (entryEditor) {
            refreshAfterEditing = true;
        } else {
            render(day);
        }
    });
}

void JournalView::clearContent() {
    if (auto *content = scroll->takeWidget()) {
        content->hide();
        content->deleteLater();
    }
}

void JournalView::render(const JournalDay &day) {
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, Theme::metric("spaceXs"), 0);
    layout->setSpacing(Theme::metric("spaceMd"));
    for (const auto &[period, title] : periodHeadings) {
        renderPeriod(*layout, period, title, day);
    }
    layout->addStretch();

    const int scrollPosition = scroll->verticalScrollBar()->value();
    clearContent();
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void JournalView::renderPeriod(
    QVBoxLayout &layout, const JournalPeriodType period, const QString &title, const JournalDay &day
) {
    auto *section = new QWidget(layout.parentWidget());
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(0);

    auto &expanded = expandedPeriods[static_cast<std::size_t>(period)];
    auto *header = new QToolButton(section);
    header->setCheckable(true);
    header->setChecked(expanded);
    header->setFocusPolicy(Qt::StrongFocus);
    header->setCursor(Qt::PointingHandCursor);
    header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    header->setStyleSheet(Theme::style(R"(
        QToolButton {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid transparent;
            border-radius: ${radiusMd}px;
        }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:pressed { background: ${statePressed}; }
        QToolButton:focus { border-color: ${borderFocus}; }
    )"));
    auto *headerLayout = new QHBoxLayout(header);
    const int inset = Theme::metric("spaceMd");
    const int padding = Theme::metric("spaceSm");
    headerLayout->setContentsMargins(inset, padding, inset, padding);
    headerLayout->setSpacing(padding);
    auto *chevron = new QLabel(header);
    chevron->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *titleLabel = new QLabel(title, header);
    titleLabel->setStyleSheet(Theme::style(R"(
        color: ${textPrimary}; font-size: ${fontSection}px; font-weight: ${fontWeightEmphasis};
    )"));
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *details = journalLabel({}, Theme::metric("fontBody"), QFont::Normal, header);
    details->setStyleSheet(Theme::style("color: ${textSecondary};"));
    details->setAttribute(Qt::WA_TransparentForMouseEvents);
    headerLayout->addWidget(chevron);
    headerLayout->addWidget(titleLabel);
    headerLayout->addWidget(details, 1);
    header->setMinimumHeight(headerLayout->minimumSize().height());
    sectionLayout->addWidget(header);

    auto *body = new QWidget(section);
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    int total = 0;
    int answered = 0;
    for (const auto &prompt : day.prompts) {
        if (prompt.periodType != period) {
            continue;
        }
        if (total > 0) {
            auto *separator = new QFrame(body);
            separator->setFixedHeight(Theme::metric("borderWidth"));
            separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
            bodyLayout->addWidget(separator);
        }
        const auto found = std::ranges::find(day.entries, std::optional{prompt.id}, &JournalEntry::promptId);
        const JournalEntry *entry = found == day.entries.end() ? nullptr : &*found;
        renderPrompt(*bodyLayout, prompt, entry);
        ++total;
        answered += entry != nullptr;
    }
    details->setText(QString("· %1 · %2/%3 beantwortet")
        .arg(periodDateLabel(period, selectedDate)).arg(answered).arg(total));
    header->setAccessibleName(title + ' ' + details->text());
    sectionLayout->addWidget(body);

    const QPixmap rightChevron = Icons::get(Icons::ChevronRight, Theme::color("textSecondary"))
                                     .pixmap(Theme::iconSize("iconStandard"));
    const QPixmap downChevron = rightChevron.transformed(QTransform().rotate(90));
    const auto setExpanded = [&expanded, chevron, body, bodyLayout, rightChevron, downChevron](const bool open) {
        expanded = open;
        chevron->setPixmap(open ? downChevron : rightChevron);
        body->setVisible(open && bodyLayout->count() > 0);
    };
    connect(header, &QToolButton::toggled, section, setExpanded);
    setExpanded(expanded);
    layout.addWidget(section);
}

void JournalView::renderPrompt(QVBoxLayout &layout, const JournalPrompt &prompt, const JournalEntry *entry) {
    auto *row = new JournalPromptRow(layout.parentWidget());
    auto *rowLayout = new QVBoxLayout(row);
    const int inset = Theme::metric("spaceMd");
    const int gap = Theme::metric("spaceXs");
    rowLayout->setContentsMargins(inset, gap, inset, gap);
    rowLayout->setSpacing(gap);

    auto *header = new QHBoxLayout;
    header->setSpacing(Theme::metric("spaceSm"));
    rowLayout->addLayout(header);

    QPixmap smallIcon;
    if (!prompt.icon.isEmpty() && smallIcon.loadFromData(prompt.icon, "PNG")) {
        smallIcon = smallIcon.scaled(Theme::iconSize("iconSmall"), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (!smallIcon.isNull() && !prompt.backgroundColor.isValid()) {
        auto *iconLabel = new QLabel(row);
        iconLabel->setPixmap(smallIcon);
        header->addWidget(iconLabel);
    }

    auto *title = journalLabel(prompt.title, Theme::metric("fontTitle"), QFont::DemiBold, row);
    const QColor titleColor = prompt.promptTextColor.isValid() ? prompt.promptTextColor : Theme::color("textPrimary");
    title->setStyleSheet(QString("color: %1;").arg(titleColor.name()));
    header->addWidget(title, 1);

    if (prompt.backgroundColor.isValid()) {
        auto *tag = new QFrame(row);
        tag->setObjectName("journalPriority");
        tag->setStyleSheet(Theme::style(R"(
            QFrame#journalPriority {
                background: ${surfaceInput};
                border: ${borderWidth}px solid ${borderSubtle};
                border-left: ${accentBorderWidth}px solid %1;
                border-radius: ${radiusMd}px;
            }
        )").arg(prompt.backgroundColor.name()));
        auto *tagLayout = new QHBoxLayout(tag);
        tagLayout->setContentsMargins(gap + 1, 0, gap + 1, 0);
        tagLayout->setSpacing(gap);
        if (!smallIcon.isNull()) {
            auto *iconLabel = new QLabel(tag);
            iconLabel->setPixmap(smallIcon);
            tagLayout->addWidget(iconLabel);
        }
        auto *tagLabel = new QLabel("Priorität", tag);
        tagLabel->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
        tagLayout->addWidget(tagLabel);
        header->addWidget(tag, 0, Qt::AlignVCenter);
    }

    auto *status = new QLabel(entry ? "Beantwortet" : "Offen", row);
    status->setStyleSheet(Theme::style("font-size: ${fontCaption}px; color: %1;")
        .arg(Theme::value(entry ? "statusCompleted" : "textSecondary")));
    header->addWidget(status);

    auto *answerLayout = new QVBoxLayout;
    answerLayout->setSpacing(gap);
    rowLayout->addLayout(answerLayout);
    QLabel *answer = nullptr;
    if (entry) {
        answer = journalLabel(entry->content, Theme::metric("fontBody"), QFont::Normal, row);
        answer->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const QColor answerColor = prompt.entryTextColor.isValid() ? prompt.entryTextColor : Theme::color("textSecondary");
        answer->setStyleSheet(QString("color: %1;").arg(answerColor.name()));
        answerLayout->addWidget(answer);
    }

    auto *actions = new QHBoxLayout(row->actions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(gap);
    auto *edit = actionButton(entry ? Icons::Edit : Icons::Add,
                              entry ? "Antwort bearbeiten" : "Antwort schreiben", row->actions);
    actions->addWidget(edit);
    connect(edit, &QToolButton::clicked, this, [this, answerLayout, answer, edit,
                                               entry = entry ? *entry : JournalEntry{.promptId = prompt.id, .date = selectedDate}] {
        editEntry(*answerLayout, answer, *edit, entry);
    });

    if (entry) {
        auto *remove = actionButton(Icons::Delete, "Antwort löschen", row->actions);
        actions->addWidget(remove);
        connect(remove, &QToolButton::clicked, this, [this, id = entry->id] { deleteEntry(id); });
    }

    auto *appearance = actionButton(Icons::Options, "Darstellung bearbeiten", row->actions);
    actions->addWidget(appearance);
    header->addWidget(row->actions);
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

    addColorPicker(*form, dialog, "Farbe des Prioritäts-Tags", prompt.backgroundColor, Theme::color("borderSubtle"));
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
