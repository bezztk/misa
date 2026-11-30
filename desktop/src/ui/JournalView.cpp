#include "JournalView.h"

#include "../api/ApiClient.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
QString periodLabel(const JournalPeriodType &period) {
    if (period.name == "Daily") return "Täglich";
    if (period.name == "Weekly") return "Wöchentlich";
    if (period.name == "Monthly") return "Monatlich";
    if (period.name == "Yearly") return "Jährlich";
    return period.name;
}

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

QDialogButtonBox *formButtons(QDialog &dialog, const bool creating) {
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(creating ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    return buttons;
}
}

JournalView::JournalView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client),
      dateButton(new DateTimeButton("Journaldatum auswählen", QDate::currentDate().startOfDay(),
                                   this, DateTimeButton::Mode::Date)),
      scroll(new QScrollArea(this)) {
    auto *layout = new QVBoxLayout(this);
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
    connect(&apiClient, &ApiClient::journalPromptsChanged, this, &JournalView::refresh);
    connect(&apiClient, &ApiClient::journalEntriesChanged, this, &JournalView::refresh);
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
    for (const auto &period : day.prompts.periodTypes) {
        renderPeriod(*layout, period, day);
    }
    layout->addStretch();

    const int scrollPosition = scroll->verticalScrollBar()->value();
    clearContent();
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void JournalView::renderPeriod(QVBoxLayout &layout, const JournalPeriodType &period, const JournalDay &day) {
    auto *section = new QWidget(layout.parentWidget());
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(Theme::metric("spaceMd"));
    sectionLayout->addWidget(heading(periodLabel(period), "fontHeading", section));

    const bool daily = period.name == "Daily";
    for (const auto &prompt : day.prompts.prompts) {
        if (prompt.periodTypeId == period.id) {
            renderPrompt(*sectionLayout, prompt.title, prompt.id, !daily, day.entries);
        }
    }
    if (daily) {
        renderPrompt(*sectionLayout, "Freie Gedanken", std::nullopt, false, day.entries);
    }
    layout.addWidget(section);
}

void JournalView::renderPrompt(
    QVBoxLayout &layout, const QString &title, const std::optional<int> promptId,
    const bool showDate, const std::vector<JournalEntry> &entries
) {
    auto *group = new QWidget(layout.parentWidget());
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(Theme::metric("spaceMd"), 0, 0, 0);
    groupLayout->setSpacing(Theme::metric("spaceSm"));
    auto *header = new QHBoxLayout;
    auto *add = actionButton(Icons::Add, "Eintrag erstellen", group);
    header->addWidget(heading(title, "fontTitle", group));
    header->addWidget(add);
    header->addStretch();
    groupLayout->addLayout(header);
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
        if (showDate) {
            auto *date = new QLabel(germanUiLocale().toString(entry.date, "dd.MM.yyyy"), group);
            date->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
            text->addWidget(date);
        }
        auto *content = new QLabel(entry.content, group);
        content->setTextFormat(Qt::PlainText);
        content->setWordWrap(true);
        content->setTextInteractionFlags(Qt::TextSelectableByMouse);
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

void JournalView::editEntry(JournalEntry entry) {
    const bool creating = entry.id == 0;
    QDialog dialog(this);
    dialog.setWindowTitle(creating ? "Journaleintrag erstellen" : "Journaleintrag bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *content = new QPlainTextEdit(entry.content, &dialog);
    content->setMinimumHeight(130);
    form->addRow("Inhalt", content);

    auto *save = formButtons(dialog, creating)->button(QDialogButtonBox::Ok);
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
    if (QMessageBox::question(this, "Journaleintrag löschen", "Diesen Eintrag löschen?",
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteJournalEntry(id);
    }
}

JournalPromptView::JournalPromptView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client),
      list(new QListWidget(this)),
      createButton(new QPushButton(Icons::get(Icons::Add), "Frage erstellen", this)),
      editButton(new QPushButton(Icons::get(Icons::Edit), "Bearbeiten", this)) {
    auto *layout = new QVBoxLayout(this);
    const int margin = Theme::metric("spaceMd");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(margin);

    auto *actions = new QHBoxLayout;
    actions->addWidget(createButton);
    actions->addWidget(editButton);
    actions->addStretch();
    layout->addLayout(actions);
    list->setAccessibleName("Journal-Fragen");
    list->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(list, 1);
    createButton->setEnabled(false);
    editButton->setEnabled(false);

    connect(createButton, &QPushButton::clicked, this, [this] { editPrompt(); });
    connect(editButton, &QPushButton::clicked, this, &JournalPromptView::editSelectedPrompt);
    connect(list, &QListWidget::itemDoubleClicked, this, &JournalPromptView::editSelectedPrompt);
    connect(list, &QListWidget::currentRowChanged, this, [this](const int row) {
        editButton->setEnabled(row >= 0);
    });
    connect(&apiClient, &ApiClient::journalPromptsChanged, this, &JournalPromptView::refresh);
}

void JournalPromptView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    refresh();
}

void JournalPromptView::refresh() {
    apiClient.getJournalPrompts(*this, [this, request = ++requestId](JournalPrompts prompts) {
        if (request != requestId) {
            return;
        }
        const int row = list->currentRow();
        const int selectedId = row >= 0 ? data.prompts[row].id : 0;
        data = std::move(prompts);
        list->clear();
        for (const auto &prompt : data.prompts) {
            const auto period = std::ranges::find(data.periodTypes, prompt.periodTypeId, &JournalPeriodType::id);
            list->addItem(prompt.title + "  ·  " + periodLabel(*period));
            if (prompt.id == selectedId) {
                list->setCurrentRow(list->count() - 1);
            }
        }
        createButton->setEnabled(!data.periodTypes.empty());
    });
}

void JournalPromptView::editSelectedPrompt() {
    if (const int row = list->currentRow(); row >= 0) {
        editPrompt(data.prompts[row]);
    }
}

void JournalPromptView::editPrompt(JournalPrompt prompt) {
    const bool creating = prompt.id == 0;
    QDialog dialog(this);
    dialog.setWindowTitle(creating ? "Journal-Frage erstellen" : "Journal-Frage bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *title = new QLineEdit(prompt.title, &dialog);
    form->addRow("Frage", title);
    QComboBox *period = nullptr;
    if (creating) {
        period = new QComboBox(&dialog);
        period->setMinimumHeight(Theme::metric("formFieldHeight"));
        period->setPlaceholderText("Periodentyp auswählen");
        for (const auto &type : data.periodTypes) {
            period->addItem(periodLabel(type), type.id);
        }
        period->setCurrentIndex(-1);
        form->addRow("Periodentyp", period);
    }

    auto *save = formButtons(dialog, creating)->button(QDialogButtonBox::Ok);
    const auto updateSave = [title, period, save] {
        save->setEnabled(!title->text().trimmed().isEmpty() && (!period || period->currentIndex() >= 0));
    };
    connect(title, &QLineEdit::textChanged, &dialog, updateSave);
    if (period) {
        connect(period, &QComboBox::currentIndexChanged, &dialog, updateSave);
    }
    updateSave();
    title->setFocus();
    if (dialog.exec() == QDialog::Accepted) {
        prompt.title = title->text().trimmed();
        if (period) {
            prompt.periodTypeId = period->currentData().toInt();
        }
        apiClient.saveJournalPrompt(prompt);
    }
}
