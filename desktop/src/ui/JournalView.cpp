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
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr int journalContentWidth = 1000;
constexpr std::pair<JournalPeriodType, const char *> periodHeadings[] = {
    {JournalPeriodType::Daily, "Täglich – Erfahrungen und Gedanken"},
    {JournalPeriodType::Weekly, "Wöchentlich – Fortschritte und Herausforderungen"},
    {JournalPeriodType::Monthly, "Monatlich – Entwicklung und Zufriedenheit"},
    {JournalPeriodType::Yearly, "Jährlich – Rückblick und Ausblick"}
};

QToolButton *actionButton(const Icons::Resource &icon, const QString &label, QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setIcon(Icons::get(icon));
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setMinimumSize(28, 28);
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setStyleSheet(Theme::style(Theme::flatToolButton));
    return button;
}

QLabel *heading(const QString &text, const char *fontSize, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    auto font = label->font();
    font.setPixelSize(Theme::metric(fontSize));
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    label->setFont(font);
    return label;
}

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
    : QWidget(parent), apiClient(client),
      dateButton(new DateTimeButton("Tagebuchdatum auswählen", QDate::currentDate().startOfDay(),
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
    layout->addWidget(scroll, 1);

    connect(previous, &QToolButton::clicked, this, [this] {
        dateButton->setDateTime(dateButton->dateTime().date().addDays(-1).startOfDay());
    });
    connect(next, &QToolButton::clicked, this, [this] {
        dateButton->setDateTime(dateButton->dateTime().date().addDays(1).startOfDay());
    });
    connect(dateButton, &DateTimeButton::dateTimeChanged, this, [this] {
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
    apiClient.getJournal(dateButton->dateTime().date(), *this, [this, request = ++requestId](JournalDay day) {
        if (request == requestId) {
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
    layout->setSpacing(Theme::metric("spaceXl"));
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
    sectionLayout->setSpacing(Theme::metric("spaceMd"));
    sectionLayout->addWidget(heading(title, "fontHeading", section));

    for (const auto &prompt : day.prompts) {
        if (prompt.periodType == period) {
            renderPrompt(*sectionLayout, &prompt, day.entries);
        }
    }
    if (period == JournalPeriodType::Daily) {
        renderPrompt(*sectionLayout, nullptr, day.entries);
    }
    layout.addWidget(section);
}

void JournalView::renderPrompt(
    QVBoxLayout &layout, const JournalPrompt *prompt, const std::vector<JournalEntry> &entries
) {
    const auto promptId = prompt ? std::optional{prompt->id} : std::nullopt;
    auto *group = new QWidget(layout.parentWidget());
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(Theme::metric("spaceMd"), 0, 0, 0);
    groupLayout->setSpacing(Theme::metric("spaceSm"));
    auto *question = new QWidget(group);
    auto *header = new QHBoxLayout(question);
    header->setContentsMargins(0, 0, 0, 0);
    auto *title = heading(prompt ? prompt->title : "Freie Gedanken", "fontTitle", question);
    const bool lightBackground = prompt && prompt->backgroundColor.isValid() &&
                                 qGray(prompt->backgroundColor.rgb()) > 128;
    const QColor darkText = Theme::color("textOnAction");
    if (prompt) {
        if (prompt->backgroundColor.isValid()) {
            question->setObjectName("journalPromptHeader");
            question->setAttribute(Qt::WA_StyledBackground);
            question->setStyleSheet(QString("QWidget#journalPromptHeader { background-color: %1; }")
                                        .arg(prompt->backgroundColor.name()));
        }
        if (prompt->promptTextColor.isValid()) {
            title->setStyleSheet(QString("color: %1;").arg(prompt->promptTextColor.name()));
        } else if (lightBackground) {
            title->setStyleSheet(QString("color: %1;").arg(darkText.name()));
        }

        const int inset = Theme::metric("spaceSm");
        header->setContentsMargins(inset, 0, inset, 0);
        QPixmap pixmap;
        if (!prompt->icon.isEmpty() && pixmap.loadFromData(prompt->icon, "PNG")) {
            auto *icon = new QLabel(question);
            icon->setPixmap(pixmap.scaled(Theme::iconSize("iconStandard"), Qt::KeepAspectRatio,
                                          Qt::SmoothTransformation));
            header->addWidget(icon);
        }
    }

    auto *add = actionButton(Icons::Add, "Eintrag erstellen", question);
    if (lightBackground) {
        add->setIcon(Icons::get(Icons::Add, darkText));
    }
    header->addWidget(title);
    header->addWidget(add);
    header->addStretch();
    if (prompt) {
        auto *options = actionButton(Icons::Options, "Fragenoptionen", question);
        if (lightBackground) {
            options->setIcon(Icons::get(Icons::Options, darkText));
        }
        options->setStyleSheet(Theme::style(Theme::flatToolButton) +
                               Theme::style(Theme::toolButtonWithoutMenuIndicator));
        auto *menu = new QMenu(options);
        menu->addAction(Icons::get(Icons::Edit), "Darstellung bearbeiten", this,
                        [this, prompt = *prompt] { editPromptAppearance(prompt); });
        options->setMenu(menu);
        options->setPopupMode(QToolButton::InstantPopup);
        header->addWidget(options);
    }
    groupLayout->addWidget(question);
    connect(add, &QToolButton::clicked, this, [this, promptId] {
        editEntry({.promptId = promptId, .date = dateButton->dateTime().date()});
    });

    for (const auto &entry : entries) {
        if (entry.promptId != promptId) {
            continue;
        }

        auto *row = new QHBoxLayout;
        auto *text = new QVBoxLayout;
        text->setSpacing(Theme::metric("spaceXs"));
        if (prompt && prompt->periodType != JournalPeriodType::Daily) {
            auto *date = new QLabel(germanUiLocale().toString(entry.date, "dd.MM.yyyy"), group);
            date->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
            text->addWidget(date);
        }
        auto *content = new QLabel(entry.content, group);
        content->setTextFormat(Qt::PlainText);
        content->setWordWrap(true);
        content->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (prompt && prompt->entryTextColor.isValid()) {
            content->setStyleSheet(QString("color: %1;").arg(prompt->entryTextColor.name()));
        }
        text->addWidget(content);
        row->addLayout(text, 1);

        auto *edit = actionButton(Icons::Edit, "Eintrag bearbeiten", group);
        auto *remove = actionButton(Icons::Delete, "Eintrag löschen", group);
        row->addWidget(edit, 0, Qt::AlignTop);
        row->addWidget(remove, 0, Qt::AlignTop);
        connect(edit, &QToolButton::clicked, this, [this, entry] { editEntry(entry); });
        connect(remove, &QToolButton::clicked, this, [this, id = entry.id] { deleteEntry(id); });
        groupLayout->addLayout(row);
    }
    layout.addWidget(group);
}

void JournalView::editPromptAppearance(JournalPrompt prompt) {
    QDialog dialog(this);
    dialog.setWindowTitle("Darstellung der Tagebuchfrage bearbeiten");
    auto *form = new QFormLayout(&dialog);
    form->addRow(heading(prompt.title, "fontTitle", &dialog));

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

void JournalView::editEntry(JournalEntry entry) {
    const bool creating = entry.id == 0;
    QDialog dialog(this);
    dialog.setWindowTitle(creating ? "Tagebucheintrag erstellen" : "Tagebucheintrag bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *content = new QPlainTextEdit(entry.content, &dialog);
    content->setMinimumHeight(130);
    form->addRow("Inhalt", content);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Ok);
    save->setText(creating ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    const auto updateSave = [content, save] {
        save->setEnabled(!content->toPlainText().trimmed().isEmpty());
    };
    connect(content, &QPlainTextEdit::textChanged, &dialog, updateSave);
    updateSave();
    content->setFocus();
    if (dialog.exec() == QDialog::Accepted) {
        entry.content = content->toPlainText();
        apiClient.saveJournalEntry(entry);
    }
}

void JournalView::deleteEntry(const int id) {
    if (QMessageBox::question(this, "Tagebucheintrag löschen", "Diesen Eintrag löschen?",
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteJournalEntry(id);
    }
}
