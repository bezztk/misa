#include "SettingsView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStyle>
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
    : QWidget(parent), apiClient(apiClient), tagPanes(new WorkspaceSplitter(Qt::Horizontal, this)),
      overview(new QScrollArea(tagPanes)), detail(new QScrollArea(tagPanes)),
      createButton(new QPushButton("Tag erstellen", this)), retryButton(new QPushButton("Erneut laden", this)),
      status(new QLabel(this)) {
    auto *layout = new QVBoxLayout(this);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->addWidget(createButton, 0, Qt::AlignLeft);
    layout->addWidget(status);
    layout->addWidget(retryButton, 0, Qt::AlignLeft);
    for (auto *pane : {overview, detail}) {
        pane->setFrameShape(QFrame::NoFrame);
        pane->setWidgetResizable(true);
        pane->setStyleSheet(Theme::style(Theme::transparentScrollArea));
        tagPanes->addWidget(pane);
    }
    overview->setAccessibleName("Tag-Übersicht");
    detail->setAccessibleName("Tag-Hierarchie");
    detail->hide();
    layout->addWidget(tagPanes, 1);

    connect(createButton, &QPushButton::clicked, this, [this] { editTag({}); });
    connect(retryButton, &QPushButton::clicked, this, &SettingsView::loadTags);
    loadTags();
}

void SettingsView::loadTags() {
    createButton->setEnabled(false);
    tagPanes->setEnabled(false);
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
        tagsByParent.clear();
        for (const auto &tag : catalog.tags) {
            tagsByParent[tag.parentId].push_back(&tag);
        }
        showTagSections();
        showTagDetails();
        status->hide();
        createButton->setEnabled(true);
        tagPanes->setEnabled(true);
    });
}

void SettingsView::showTagSections() {
    auto *content = new QWidget;
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(Theme::metric("spaceSm"));

    const auto roots = tagsByParent.value(0);
    const auto addSection = [this, content, sections, &roots](const QString &title, const std::optional<int> typeId) {
        auto *section = new QVBoxLayout;
        section->setSpacing(Theme::metric("spaceXs"));
        sections->addLayout(section);

        auto *heading = new QLabel(title, content);
        heading->setTextFormat(Qt::PlainText);
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        section->addWidget(heading);

        auto *row = new FlowLayout;
        section->addLayout(row);
        for (const auto *tag : roots) {
            const auto &ids = tag->entityTypeIds;
            const bool showTag = typeId ? std::ranges::find(ids, *typeId) != ids.end() : ids.size() != 1;
            if (!showTag) {
                continue;
            }
            auto *button = createTagButton(*tag, content);
            row->addWidget(button);
            if (tagsByParent.contains(tag->id)) {
                connect(button, &QPushButton::clicked, this, [this, id = tag->id] { toggleTagDetails(id); });
            }
        }
        if (row->count() == 0) {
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
    overview->setWidget(content);
}

void SettingsView::toggleTagDetails(const int tagId) {
    detailRootId = detailRootId == tagId ? 0 : tagId;
    expandedTags.clear();
    showTagDetails();
}

void SettingsView::showTagDetails() {
    const auto root = std::ranges::find_if(catalog.tags, [this](const TagListItem &tag) {
        return tag.id == detailRootId && tag.parentId == 0;
    });
    if (root == catalog.tags.end() || !tagsByParent.contains(detailRootId)) {
        detailRootId = 0;
        expandedTags.clear();
        detail->hide();
        return;
    }

    auto *content = new QWidget;
    auto *rows = new QVBoxLayout(content);
    rows->setContentsMargins(Theme::metric("spaceMd"), 0, 0, 0);
    rows->setSpacing(Theme::metric("spaceXs"));

    auto *rootButton = createTagButton(*root, content);
    rootButton->setIcon(rootButton->style()->standardIcon(QStyle::SP_ArrowDown));
    rows->addWidget(rootButton, 0, Qt::AlignLeft);
    connect(rootButton, &QPushButton::clicked, this, [this, id = root->id] { toggleTagDetails(id); });
    auto *children = new QVBoxLayout;
    children->setContentsMargins(Theme::metric("spaceLg"), 0, 0, 0);
    children->setSpacing(Theme::metric("spaceXs"));
    rows->addLayout(children);
    addTagChildren(root->id, *children);
    rows->addStretch();

    detail->setWidget(content);
    if (detail->isHidden()) {
        detail->show();
        const int detailWidth = tagPanes->width() / 3;
        tagPanes->setSizes({tagPanes->width() - detailWidth, detailWidth});
    }
}

void SettingsView::addTagChildren(const int parentId, QVBoxLayout &rows) {
    auto *content = rows.parentWidget();
    const auto children = tagsByParent.constFind(parentId);
    if (children == tagsByParent.cend()) {
        return;
    }

    for (const auto *tag : children.value()) {
        auto *button = createTagButton(*tag, content);
        rows.addWidget(button, 0, Qt::AlignLeft);
        if (!tagsByParent.contains(tag->id)) {
            continue;
        }

        auto *branch = new QWidget(content);
        auto *branchRows = new QVBoxLayout(branch);
        branchRows->setContentsMargins(Theme::metric("spaceLg"), 0, 0, 0);
        branchRows->setSpacing(Theme::metric("spaceXs"));
        branch->hide();
        rows.addWidget(branch);

        button->setCheckable(true);
        connect(button, &QPushButton::toggled, branch, [this, id = tag->id, button, branch, branchRows](const bool open) {
            if (open) {
                expandedTags.insert(id);
                if (branchRows->count() == 0) {
                    addTagChildren(id, *branchRows);
                }
            } else {
                expandedTags.remove(id);
            }
            button->setIcon(button->style()->standardIcon(open ? QStyle::SP_ArrowDown : QStyle::SP_ArrowRight));
            branch->setVisible(open);
        });
        button->setChecked(expandedTags.contains(tag->id));
    }
}

QPushButton *SettingsView::createTagButton(const TagListItem &tag, QWidget *parent) {
    QString label = QStringLiteral("#") + tag.name;
    if (tag.entityTypeIds.empty()) {
        label += " (ohne Typzuordnung)";
    }
    auto *button = new QPushButton(QString(label).replace('&', "&&"), parent);
    static const QString style = Theme::style(R"(
        QPushButton {
            background: transparent;
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusMd}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:focus { border-color: ${borderFocus}; }
    )");
    button->setStyleSheet(style);
    button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    button->setToolTip(QStringLiteral("<qt>%1</qt>").arg(label.toHtmlEscaped()));
    if (tagsByParent.contains(tag.id)) {
        button->setCursor(Qt::PointingHandCursor);
        button->setIcon(button->style()->standardIcon(QStyle::SP_ArrowRight));
        button->setIconSize(Theme::iconSize("iconSmall"));
    }

    auto *edit = new QAction(Icons::get(Icons::Edit), "Bearbeiten", button);
    button->addAction(edit);
    button->setContextMenuPolicy(Qt::ActionsContextMenu);
    connect(edit, &QAction::triggered, this, [this, tag] { editTag(tag); });
    return button;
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
    tagPanes->setEnabled(false);
    status->setText("Tag wird gespeichert …");
    status->show();
    apiClient.saveTag(tag, *this, [this](const bool saved) {
        if (saved) {
            loadTags();
            return;
        }
        status->setText("Tag konnte nicht gespeichert werden.");
        createButton->setEnabled(true);
        tagPanes->setEnabled(true);
    });
}
