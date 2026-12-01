#include "JournalView.h"

#include "../api/ApiClient.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QBuffer>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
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
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr int journalContentWidth = 1000;
struct PeriodHeading {
    JournalPeriodType period;
    const char *title;
    const char *subtitle;
};
constexpr PeriodHeading periodHeadings[] = {
    {JournalPeriodType::Daily, "Täglich", "Erfahrungen und Gedanken"},
    {JournalPeriodType::Weekly, "Wöchentlich", "Fortschritte und Herausforderungen"},
    {JournalPeriodType::Monthly, "Monatlich", "Entwicklung und Zufriedenheit"},
    {JournalPeriodType::Yearly, "Jährlich", "Rückblick und Ausblick"}
};

QToolButton *actionButton(const Icons::Resource &icon, const QString &label, QWidget *parent,
                          const bool lightBackground = false) {
    auto *button = new QToolButton(parent);
    button->setIcon(lightBackground ? Icons::get(icon, Theme::color("textOnAction")) : Icons::get(icon));
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setFixedSize(28, 28);
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setStyleSheet(Theme::style(R"(
        QToolButton {
            background: transparent;
            border: ${borderWidth}px solid transparent;
            border-radius: ${radiusMd}px;
            padding: 0;
        }
        QToolButton:enabled:hover { background: %1; }
        QToolButton:enabled:pressed { background: %2; }
        QToolButton:focus { border-color: %3; }
    )").arg(lightBackground ? "rgba(0, 0, 0, 18)" : Theme::value("stateHover"),
           lightBackground ? "rgba(0, 0, 0, 36)" : Theme::value("statePressed"),
           Theme::value(lightBackground ? "textOnAction" : "borderFocus")));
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

class JournalEntryRow final : public QWidget {
public:
    explicit JournalEntryRow(QWidget *parent) : QWidget(parent), actions(new QWidget(this)) {
        auto policy = actions->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        actions->setSizePolicy(policy);
        actions->hide();
    }

    QWidget *const actions;

protected:
    void enterEvent(QEnterEvent *event) override {
        QWidget::enterEvent(event);
        actions->show();
    }

    void leaveEvent(QEvent *event) override {
        QWidget::leaveEvent(event);
        actions->hide();
    }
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
    header->addStretch();
    header->addWidget(previous);
    header->addWidget(dateButton);
    header->addWidget(next);
    header->addStretch();
    layout->addLayout(header);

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
    connect(dateButton, &DateTimeButton::dateTimeChanged, this, [this] {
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
        clearContent();
        refresh();
    });
    connect(&apiClient, &ApiClient::journalEntriesChanged, this, &JournalView::refresh);
    connect(&apiClient, &ApiClient::journalPromptAppearanceChanged, this, &JournalView::refresh);
}

void JournalView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    refresh();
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
    const int margin = Theme::metric("spaceMd");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(Theme::metric("spaceXl") + Theme::metric("spaceSm"));
    for (const auto &[period, title, subtitle] : periodHeadings) {
        renderPeriod(*layout, period, title, subtitle, day);
    }
    layout->addStretch();

    const int scrollPosition = scroll->verticalScrollBar()->value();
    clearContent();
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void JournalView::renderPeriod(
    QVBoxLayout &layout, const JournalPeriodType period, const QString &title,
    const QString &subtitle, const JournalDay &day
) {
    auto *section = new QWidget(layout.parentWidget());
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(Theme::metric("spaceMd"));
    auto *headings = new QVBoxLayout;
    headings->setSpacing(Theme::metric("spaceTight"));
    headings->addWidget(journalLabel(title, Theme::metric("fontHeading"), QFont::DemiBold, section));
    auto *subtitleLabel = journalLabel(subtitle, 13, QFont::Normal, section);
    subtitleLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
    headings->addWidget(subtitleLabel);
    sectionLayout->addLayout(headings);

    auto *separator = new QFrame(section);
    separator->setFixedHeight(Theme::metric("borderWidth"));
    separator->setStyleSheet(Theme::style("background: ${borderSubtle}; border: 0;"));
    sectionLayout->addWidget(separator);

    for (const auto &prompt : day.prompts) {
        if (prompt.periodType == period) {
            renderPrompt(*sectionLayout, prompt, day.entries);
        }
    }
    layout.addWidget(section);
}

void JournalView::renderPrompt(
    QVBoxLayout &layout, const JournalPrompt &prompt, const std::vector<JournalEntry> &entries
) {
    const int promptId = prompt.id;
    auto *group = new QWidget(layout.parentWidget());
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(0, 0, 0, 0);
    groupLayout->setSpacing(Theme::metric("spaceSm"));
    auto *question = new QWidget(group);
    auto *header = new QHBoxLayout(question);
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(Theme::metric("spaceSm"));
    auto *title = journalLabel(prompt.title, Theme::metric("fontTitle"), QFont::Medium, question);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    const bool lightBackground = prompt.backgroundColor.isValid() && qGray(prompt.backgroundColor.rgb()) > 128;
    const QColor darkText = Theme::color("textOnAction");
    if (prompt.backgroundColor.isValid()) {
        question->setObjectName("journalPromptHeader");
        question->setAttribute(Qt::WA_StyledBackground);
        question->setStyleSheet(QString("QWidget#journalPromptHeader { background-color: %1; }")
                                    .arg(prompt.backgroundColor.name()));
        header->setContentsMargins(Theme::metric("spaceSm"), 0, 0, 0);
    }
    if (prompt.promptTextColor.isValid()) {
        title->setStyleSheet(QString("color: %1;").arg(prompt.promptTextColor.name()));
    } else if (lightBackground) {
        title->setStyleSheet(QString("color: %1;").arg(darkText.name()));
    }

    QPixmap pixmap;
    if (!prompt.icon.isEmpty() && pixmap.loadFromData(prompt.icon, "PNG")) {
        auto *icon = new QLabel(question);
        icon->setPixmap(pixmap.scaled(Theme::iconSize("iconStandard"), Qt::KeepAspectRatio,
                                      Qt::SmoothTransformation));
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        header->addWidget(icon);
    }

    question->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *menu = new QMenu(question);
    menu->addAction(Icons::get(Icons::Edit), "Darstellung bearbeiten", this,
                    [this, prompt] { editPromptAppearance(prompt); });
    connect(question, &QWidget::customContextMenuRequested, menu, [question, menu](const QPoint &position) {
        menu->popup(question->mapToGlobal(position));
    });

    auto *add = actionButton(Icons::Add, "Eintrag erstellen", question, lightBackground);
    header->addWidget(title, 1);
    header->addWidget(add, 0, Qt::AlignVCenter);
    groupLayout->addWidget(question);

    auto *entryLayout = new QVBoxLayout;
    entryLayout->setContentsMargins(Theme::metric("spaceMd"), 0, 0, 0);
    entryLayout->setSpacing(Theme::metric("spaceSm"));
    groupLayout->addLayout(entryLayout);
    connect(add, &QToolButton::clicked, this, [this, entryLayout, add, promptId] {
        editEntry(*entryLayout, nullptr, *add, {.promptId = promptId, .date = selectedDate});
    });

    for (const auto &entry : entries) {
        if (entry.promptId != promptId) {
            continue;
        }

        auto *row = new JournalEntryRow(group);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(Theme::metric("spaceSm"));
        auto *text = new QVBoxLayout;
        text->setSpacing(Theme::metric("spaceXs"));
        if (prompt.periodType != JournalPeriodType::Daily) {
            auto *date = journalLabel(germanUiLocale().toString(entry.date, "dd.MM.yyyy"),
                                      Theme::metric("fontCaption"), QFont::Normal, row);
            date->setStyleSheet(Theme::style("color: ${textSecondary};"));
            text->addWidget(date);
        }
        auto *content = journalLabel(entry.content, Theme::metric("fontBody"), QFont::Normal, row);
        content->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (prompt.entryTextColor.isValid()) {
            content->setStyleSheet(QString("color: %1;").arg(prompt.entryTextColor.name()));
        }
        text->addWidget(content);
        rowLayout->addLayout(text, 1);

        auto *actions = new QHBoxLayout(row->actions);
        actions->setContentsMargins(0, 0, 0, 0);
        actions->setSpacing(Theme::metric("spaceXs"));
        auto *edit = actionButton(Icons::Edit, "Eintrag bearbeiten", row->actions);
        auto *remove = actionButton(Icons::Delete, "Eintrag löschen", row->actions);
        actions->addWidget(edit);
        actions->addWidget(remove);
        rowLayout->addWidget(row->actions, 0, Qt::AlignTop);
        connect(edit, &QToolButton::clicked, this, [this, entryLayout, row, edit, entry] {
            editEntry(*entryLayout, row, *edit, entry);
        });
        connect(remove, &QToolButton::clicked, this, [this, id = entry.id] { deleteEntry(id); });
        entryLayout->addWidget(row);
    }
    layout.addWidget(group);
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
        const QString file = QFileDialog::getOpenFileName(&dialog, "Icon auswählen", {}, "Icons (*.png *.ico)");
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

    addColorPicker(*form, dialog, "Hintergrundfarbe der Frage", prompt.backgroundColor, Theme::color("surfaceBase"));
    addColorPicker(*form, dialog, "Textfarbe der Frage", prompt.promptTextColor, Theme::color("textPrimary"));
    addColorPicker(*form, dialog, "Textfarbe der Einträge", prompt.entryTextColor, Theme::color("textPrimary"));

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
    input->setAccessibleName(creating ? "Tagebucheintrag schreiben" : "Tagebucheintrag bearbeiten");
    input->setPlaceholderText("Eintrag schreiben …");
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
    if (QMessageBox::question(this, "Tagebucheintrag löschen", "Diesen Eintrag löschen?",
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes &&
        discardEntryEditor()) {
        apiClient.deleteJournalEntry(id);
        if (refreshAfterEditing) {
            refresh();
        }
    }
}
