#include "SettingsView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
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

    QHash<int, std::vector<const TagListItem *>> children;
    for (const auto &tag : catalog.tags) {
        children[tag.parentId].push_back(&tag);
    }
    const auto roots = children.value(0);
    const auto addTag = [this, content, &children](const auto &addChild, QVBoxLayout &section,
                                                  const TagListItem &tag, const int depth) -> void {
        QString label = tag.name;
        if (tag.entityTypeIds.empty()) {
            label += " (ohne Typzuordnung)";
        }
        auto *button = new QPushButton(label.replace('&', "&&"), content);
        button->setFlat(true);
        auto *row = new QHBoxLayout;
        row->setContentsMargins(depth * Theme::metric("spaceLg"), 0, 0, 0);
        row->addWidget(button, 0, Qt::AlignLeft);
        section.addLayout(row);
        connect(button, &QPushButton::clicked, this, [this, tag] { editTag(tag); });

        if (const auto found = children.constFind(tag.id); found != children.cend()) {
            for (const auto *child : found.value()) {
                addChild(addChild, section, *child, depth + 1);
            }
        }
    };

    const auto addSection = [&](const QString &title, const std::optional<int> typeId) {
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
        for (const auto *tag : roots) {
            const auto &ids = tag->entityTypeIds;
            const bool showBranch = typeId ? std::ranges::find(ids, *typeId) != ids.end() : ids.size() != 1;
            if (showBranch) {
                hasTags = true;
                addTag(addTag, *section, *tag, 0);
            }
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
    auto *parentSearch = new QLineEdit(&dialog);
    parentSearch->setPlaceholderText("Nach Tag-Namen suchen");
    form->addRow("Suche", parentSearch);
    auto *parentChoice = new QComboBox(&dialog);
    parentChoice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    parentChoice->setMinimumContentsLength(25);
    form->addRow("Übergeordnetes Tag", parentChoice);

    auto *choices = new QScrollArea(&dialog);
    choices->setWidgetResizable(true);
    choices->setFrameShape(QFrame::NoFrame);
    choices->setMinimumHeight(Theme::metric("formFieldHeight") * 6);
    auto *choiceContent = new QWidget;
    auto *choiceLayout = new QVBoxLayout(choiceContent);
    choiceLayout->setContentsMargins(0, 0, 0, 0);
    std::vector<std::pair<int, QCheckBox *>> typeChecks;
    const bool inheritsTypes = tag.parentId || tag.tagGroupId;
    for (const auto &type : catalog.entityTypes) {
        auto *check = new QCheckBox(entityTypeLabel(type), choiceContent);
        check->setChecked(!inheritsTypes && std::ranges::find(tag.entityTypeIds, type.id) != tag.entityTypeIds.end());
        choiceLayout->addWidget(check);
        typeChecks.emplace_back(type.id, check);
    }
    choiceLayout->addStretch();
    choices->setWidget(choiceContent);
    form->addRow("Entitätstypen", choices);

    const auto selectedTypes = [&typeChecks] {
        std::vector<int> ids;
        for (const auto &[id, check] : typeChecks) {
            if (check->isChecked()) {
                ids.push_back(id);
            }
        }
        return ids;
    };

    QHash<int, int> parentById;
    QHash<QString, int> nameCounts;
    for (const auto &candidate : catalog.tags) {
        parentById.insert(candidate.id, candidate.parentId);
        ++nameCounts[candidate.name];
    }
    const auto isInOwnBranch = [&parentById, id = tag.id](int candidateId) {
        while (candidateId) {
            if (candidateId == id) {
                return true;
            }
            candidateId = parentById.value(candidateId);
        }
        return false;
    };

    const auto refreshParents = [&] {
        const QSignalBlocker blocker(parentChoice);
        const int selectedId = parentChoice->count() ? parentChoice->currentData().toInt() : tag.parentId;
        const auto types = inheritsTypes ? tag.entityTypeIds : selectedTypes();
        const auto query = parentSearch->text().trimmed();
        parentChoice->clear();
        parentChoice->addItem("Kein übergeordnetes Tag", 0);
        for (const auto &candidate : catalog.tags) {
            const auto &candidateTypes = candidate.entityTypeIds;
            const bool coversTypes = std::ranges::all_of(types, [&candidateTypes](const int id) {
                return std::ranges::find(candidateTypes, id) != candidateTypes.end();
            });
            if (!coversTypes || isInOwnBranch(candidate.id)) {
                continue;
            }
            if (candidate.id == selectedId || candidate.name.contains(query, Qt::CaseInsensitive)) {
                const auto label = nameCounts.value(candidate.name) > 1
                    ? QStringLiteral("%1 (#%2)").arg(candidate.name).arg(candidate.id) : candidate.name;
                parentChoice->addItem(label, candidate.id);
            }
        }
        parentChoice->setCurrentIndex(std::max(0, parentChoice->findData(selectedId)));
    };
    const auto updateTypeVisibility = [form, choices, parentChoice, grouped = tag.tagGroupId != 0] {
        form->setRowVisible(choices, !grouped && parentChoice->currentData().toInt() == 0);
    };
    refreshParents();
    updateTypeVisibility();
    connect(parentSearch, &QLineEdit::textChanged, &dialog, refreshParents);
    connect(parentChoice, &QComboBox::currentIndexChanged, &dialog, updateTypeVisibility);
    for (const auto &[id, check] : typeChecks) {
        connect(check, &QCheckBox::toggled, &dialog, refreshParents);
    }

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
    tag.parentId = parentChoice->currentData().toInt();
    tag.entityTypeIds = selectedTypes();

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
