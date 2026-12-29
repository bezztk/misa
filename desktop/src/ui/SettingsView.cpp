#include "SettingsView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace {
QString entityTypeLabel(const TagTypeOption &type) {
    static const QHash<QString, QString> labels{
        {"domain_node", "Aufschriebe"}, {"systemtask", "Aufgaben"}, {"flashcard", "Karteikarten"},
        {"calendar_entry", "Kalendereinträge"}, {"ideas", "Ideen"}, {"media", "Medien"},
        {"routine", "Routinen"}, {"goal", "Ziele"}, {"person", "Personen"}, {"track", "Musik"},
        {"journal_entry", "Tagebucheinträge"}, {"product", "Produkte"}, {"dance", "Tanz"},
        {"fitness_exercise", "Fitnessübungen"}, {"workout_plan", "Trainingspläne"}
    };
    return labels.value(type.name, type.name);
}
}

SettingsView::SettingsView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), scroll(new QScrollArea(this)),
      createButton(new QPushButton("Tag erstellen", this)), retryButton(new QPushButton("Erneut laden", this)),
      status(new QLabel(this)) {
    auto *layout = new QVBoxLayout(this);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->addWidget(createButton, 0, Qt::AlignLeft);
    layout->addWidget(status);
    layout->addWidget(retryButton, 0, Qt::AlignLeft);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    layout->addWidget(scroll, 1);

    connect(createButton, &QPushButton::clicked, this, [this] { editTag({}); });
    connect(retryButton, &QPushButton::clicked, this, &SettingsView::loadTags);
    loadTags();
}

void SettingsView::loadTags() {
    createButton->setEnabled(false);
    scroll->setEnabled(false);
    retryButton->hide();
    status->setText("Tags werden geladen …");
    status->show();
    apiClient.getTagCatalog(*this, [this](std::optional<TagCatalog> loaded) {
        if (!loaded) {
            status->setText("Tags konnten nicht geladen werden.");
            retryButton->show();
            return;
        }
        catalog = std::move(*loaded);
        showTagSections();
        status->hide();
        createButton->setEnabled(true);
        scroll->setEnabled(true);
    });
}

void SettingsView::showTagSections() {
    auto *content = new QWidget;
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(Theme::metric("spaceSm"));

    const auto addSection = [this, content, sections](const QString &title, const std::optional<int> typeId) {
        auto *section = new QVBoxLayout;
        section->setSpacing(Theme::metric("spaceXs"));
        sections->addLayout(section);

        auto *heading = new QLabel(title, content);
        heading->setTextFormat(Qt::PlainText);
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        section->addWidget(heading);

        bool hasTags = false;
        for (const auto &tag : catalog.tags) {
            const auto &ids = tag.entityTypeIds;
            const bool showTag = typeId ? std::ranges::find(ids, *typeId) != ids.end() : ids.size() != 1;
            if (!showTag) {
                continue;
            }
            hasTags = true;
            QString label = tag.name;
            if (ids.empty()) {
                label += " (ohne Typzuordnung)";
            }
            auto *button = new QPushButton(label.replace('&', "&&"), content);
            button->setFlat(true);
            section->addWidget(button, 0, Qt::AlignLeft);
            connect(button, &QPushButton::clicked, this, [this, tag] { editTag(tag); });
        }
        if (!hasTags) {
            auto *empty = new QLabel("Keine Tags zugeordnet", content);
            empty->setStyleSheet(Theme::style("color: ${textSecondary};"));
            section->addWidget(empty);
        }
    };

    addSection("Systemübergreifend", std::nullopt);
    for (const auto &type : catalog.entityTypes) {
        addSection(entityTypeLabel(type), type.id);
    }
    sections->addStretch();
    scroll->setWidget(content);
}

void SettingsView::editTag(TagListItem tag) {
    QDialog dialog(this);
    dialog.setWindowTitle(tag.id ? "Tag bearbeiten" : "Tag erstellen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *name = new QLineEdit(tag.name, &dialog);
    form->addRow("Name", name);
    auto *choices = new QScrollArea(&dialog);
    choices->setWidgetResizable(true);
    choices->setFrameShape(QFrame::NoFrame);
    choices->setMinimumHeight(Theme::metric("formFieldHeight") * 6);
    auto *choiceContent = new QWidget;
    auto *choiceLayout = new QVBoxLayout(choiceContent);
    choiceLayout->setContentsMargins(0, 0, 0, 0);
    std::vector<std::pair<int, QCheckBox *>> typeChecks;
    for (const auto &type : catalog.entityTypes) {
        auto *check = new QCheckBox(entityTypeLabel(type), choiceContent);
        check->setChecked(std::ranges::find(tag.entityTypeIds, type.id) != tag.entityTypeIds.end());
        choiceLayout->addWidget(check);
        typeChecks.emplace_back(type.id, check);
    }
    choiceLayout->addStretch();
    choices->setWidget(choiceContent);
    form->addRow("Entitätstypen", choices);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(tag.id ? "Speichern" : "Erstellen");
    save->setEnabled(!name->text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(name, &QLineEdit::textChanged, save, [save](const QString &value) {
        save->setEnabled(!value.trimmed().isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    name->setFocus();
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }

    tag.name = name->text().trimmed();
    tag.entityTypeIds.clear();
    for (const auto &[id, check] : typeChecks) {
        if (check->isChecked()) {
            tag.entityTypeIds.push_back(id);
        }
    }

    createButton->setEnabled(false);
    scroll->setEnabled(false);
    status->setText("Tag wird gespeichert …");
    status->show();
    apiClient.saveTag(tag, *this, [this](const bool saved) {
        if (saved) {
            loadTags();
            return;
        }
        status->setText("Tag konnte nicht gespeichert werden.");
        createButton->setEnabled(true);
        scroll->setEnabled(true);
    });
}
