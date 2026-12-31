#include "SettingsView.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace {
constexpr int groupParentRole = comboBoxCountRole + 1;

QString entityTypeLabel(const TagTypeOption &type) {
    static const QHash<QString, QString> labels{
        {"domain_node", "Aufschriebe"}, {"systemtask", "Aufgaben"}, {"flashcard", "Karteikarten"},
        {"calendar_entry", "Kalendereinträge"}, {"ideas", "Ideen"}, {"media", "Medien"},
        {"routine", "Routinen"}, {"goal", "Ziele"}, {"person", "Personen"}, {"track", "Musik"},
        {"journal_entry", "Tagebucheinträge"}, {"product", "Produkte"}, {"dance", "Tanz"},
        {"fitness_exercise", "Fitnessübungen"}, {"workout_plan", "Trainingspläne"},
        {"media_asset", "Galerie-Medien"}, {"source", "Quellen"}, {"text_entry", "Texteinträge"},
        {"book", "Bücher"}
    };
    return labels.value(type.name, type.name);
}

QString selectionModeLabel(const bool allowMultiple) {
    return allowMultiple ? QStringLiteral("Mehrfachauswahl") : QStringLiteral("Einzelauswahl");
}

QPushButton *createCatalogButton(const QString &label, const bool global, QWidget *parent) {
    auto *button = new QPushButton(QString(label).replace('&', "&&"), parent);
    button->setProperty("tagChip", true);
    button->setProperty("globalTag", global);
    button->setStyleSheet(ChipStyle::tagButtonStyle());
    button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    button->setIconSize(Theme::iconSize("iconSmall"));
    button->setAccessibleName(label);
    button->setToolTip(QStringLiteral("<qt>%1</qt>").arg(label.toHtmlEscaped()));
    button->setContextMenuPolicy(Qt::ActionsContextMenu);
    return button;
}

void setTagScrollContent(QScrollArea &pane, QWidget *content, const bool preservePosition = false) {
    const int position = preservePosition ? pane.verticalScrollBar()->value() : 0;
    if (auto *previous = pane.takeWidget()) {
        previous->hide();
        previous->deleteLater();
    }
    if (content) {
        pane.setWidget(content);
        content->setAutoFillBackground(false);
        pane.verticalScrollBar()->setValue(position);
    }
}

QLabel *tagDetailNote(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    return label;
}

void sortTagBranches(QHash<int, std::vector<const TagListItem *>> &branches) {
    for (auto &tags : branches) {
        std::ranges::stable_sort(tags, [](const auto *left, const auto *right) {
            return ChipStyle::tagDisplayOrder(*left, *right);
        });
    }
}

struct EntityTypeChecks {
    QScrollArea *area;
    std::vector<std::pair<int, QCheckBox *>> checks;

    std::vector<int> selectedIds() const {
        std::vector<int> ids;
        for (const auto &[id, check] : checks) {
            if (check->isChecked()) {
                ids.push_back(id);
            }
        }
        return ids;
    }
};

EntityTypeChecks createTypeChecks(QWidget &parent, const std::vector<TagTypeOption> &types,
                                  const std::vector<int> &selected) {
    EntityTypeChecks field{new QScrollArea(&parent), {}};
    field.area->setWidgetResizable(true);
    field.area->setFrameShape(QFrame::NoFrame);
    field.area->setMinimumHeight(Theme::metric("formFieldHeight") * 6);
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    for (const auto &type : types) {
        auto *check = new QCheckBox(entityTypeLabel(type), content);
        check->setChecked(std::ranges::find(selected, type.id) != selected.end());
        layout->addWidget(check);
        field.checks.emplace_back(type.id, check);
    }
    layout->addStretch();
    field.area->setWidget(content);
    return field;
}

bool acceptEditor(QDialog &dialog, QLineEdit &name, const bool editing) {
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(editing ? "Speichern" : "Erstellen");
    save->setEnabled(!name.text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(&name, &QLineEdit::textChanged, save, [save](const QString &value) {
        save->setEnabled(!value.trimmed().isEmpty());
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    name.setFocus();
    return execDialog(dialog) == QDialog::Accepted;
}
}

SettingsView::SettingsView(ApiClient &apiClient, QWidget *parent)
    : ViewTemplate({}, {}, parent), apiClient(apiClient),
      overview(new QScrollArea(this)), detail(new QScrollArea(this)),
      createTagAction(new QAction(Icons::get(Icons::Hashtag), "Tag erstellen", this)),
      createGroupAction(new QAction(Icons::get(Icons::Add), "Gruppe erstellen", this)),
      retryButton(new QPushButton("Erneut laden", this)),
      status(new QLabel(this)) {
    auto *navigation = new QListWidget(this);
    prepareNavigationList(*navigation);
    navigation->setAccessibleName("Einstellungsbereiche");
    navigation->addItem("Tag-Verwaltung");
    navigation->setCurrentRow(0);
    addSidebar(navigation);

    addToolbarAction(*createTagAction);
    addToolbarAction(*createGroupAction);
    connect(createTagAction, &QAction::triggered, this, [this] { editTag({}); });
    connect(createGroupAction, &QAction::triggered, this, [this] { editTagGroup({}); });

    for (auto *pane : {overview, detail}) {
        pane->setFrameShape(QFrame::NoFrame);
        pane->setWidgetResizable(true);
        pane->setStyleSheet(Theme::style(Theme::transparentScrollArea));
        pane->viewport()->setAutoFillBackground(false);
    }
    overview->setAccessibleName("Tag-Übersicht");
    detail->setAccessibleName("Tag-Details");

    auto *catalogPage = new QWidget(this);
    auto *layout = new QVBoxLayout(catalogPage);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->addWidget(status);
    layout->addWidget(retryButton, 0, Qt::AlignLeft);
    layout->addWidget(overview, 1);
    addContentWidget(catalogPage);
    addDetailPanel(detail, 33);
    setDetailPanelEnabled(false);

    connect(retryButton, &QPushButton::clicked, this, &SettingsView::loadTags);
    loadTags();
}

void SettingsView::loadTags() {
    setCatalogEnabled(false);
    retryButton->hide();
    status->setText("Tags und Gruppen werden geladen …");
    status->show();
    apiClient.getTagCatalog(*this, [this](std::optional<TagCatalog> loaded) {
        if (!loaded) {
            status->setText("Tags und Gruppen konnten nicht geladen werden.");
            retryButton->show();
            return;
        }
        catalog = std::move(*loaded);
        tagsByParent.clear();
        tagsByGroup.clear();
        for (const auto &tag : catalog.tags) {
            if (tag.parentId == 0 && tag.tagGroupId) {
                tagsByGroup[tag.tagGroupId].push_back(&tag);
            } else {
                tagsByParent[tag.parentId].push_back(&tag);
            }
        }
        sortTagBranches(tagsByParent);
        sortTagBranches(tagsByGroup);
        showTagSections();
        loadTagReferences();
        status->hide();
        setCatalogEnabled(true);
    });
}

void SettingsView::setCatalogEnabled(const bool enabled) {
    createTagAction->setEnabled(enabled);
    createGroupAction->setEnabled(enabled);
    overview->setEnabled(enabled);
    detail->setEnabled(enabled);
    setDetailPanelEnabled(enabled && detailRoot != TagParent{});
}

void SettingsView::finishSave(const bool saved, const QString &failureMessage) {
    if (saved) {
        loadTags();
        return;
    }
    status->setText(failureMessage);
    setCatalogEnabled(true);
}

void SettingsView::showTagSections() {
    auto *content = new QWidget;
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(Theme::metric("spaceSm"));

    struct CatalogChip {
        QString name;
        bool isGlobal;
        QPushButton *button;
    };
    const auto roots = tagsByParent.value(0);
    const auto addSection = [this, content, sections, &roots](const QString &title, const std::optional<int> typeId) {
        auto *section = new QVBoxLayout;
        section->setSpacing(Theme::metric("spaceXs"));
        sections->addLayout(section);

        auto *heading = new QLabel(title, content);
        heading->setTextFormat(Qt::PlainText);
        auto font = heading->font();
        font.setPixelSize(Theme::metric("fontSection"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        heading->setFont(font);
        section->addWidget(heading);

        auto *row = new FlowLayout;
        section->addLayout(row);
        std::vector<CatalogChip> chips;
        for (const auto &group : catalog.groups) {
            const auto &ids = group.entityTypeIds;
            const bool showGroup = typeId ? ids.empty() || std::ranges::find(ids, *typeId) != ids.end()
                                          : ids.size() != 1;
            if (showGroup) {
                chips.push_back({group.name, group.isGlobal, createGroupButton(group, content)});
            }
        }
        for (const auto *tag : roots) {
            const auto &ids = tag->entityTypeIds;
            const bool showTag = typeId ? std::ranges::find(ids, *typeId) != ids.end() : ids.size() != 1;
            if (!showTag) {
                continue;
            }
            chips.push_back({tag->name, tag->isGlobal, createTagButton(*tag, content)});
        }
        std::ranges::stable_sort(chips, ChipStyle::tagDisplayOrder);
        for (const auto &chip : chips) {
            row->addWidget(chip.button);
        }
        if (chips.empty()) {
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
    setTagScrollContent(*overview, content);
}

void SettingsView::setTagDetails(const TagParent root) {
    if (detailRoot != root) {
        detailRoot = root;
        collapsedTags.clear();
        detail->verticalScrollBar()->setValue(0);
    }
    loadTagReferences();
    const bool hasDetails = detailRoot != TagParent{};
    setDetailPanelEnabled(hasDetails);
    setDetailPanelExpanded(hasDetails);
}

void SettingsView::loadTagReferences() {
    const int request = ++referenceRequest;
    referencesByTag.clear();
    showTagDetails("Zuordnungen werden geladen …");
    if (detailRoot == TagParent{}) {
        return;
    }

    const bool group = detailRoot.groupId != 0;
    apiClient.getTagReferences(group ? detailRoot.groupId : detailRoot.tagId, group, *this,
                              [this, request](std::optional<std::vector<TagReference>> loaded) {
        if (request != referenceRequest) {
            return;
        }
        if (!loaded) {
            showTagDetails("Zuordnungen konnten nicht geladen werden.");
            return;
        }
        for (auto &reference : *loaded) {
            referencesByTag[reference.tagId].push_back(std::move(reference));
        }
        showTagDetails();
    });
}

void SettingsView::showTagDetails(const QString &referenceStatus) {
    const auto tag = std::ranges::find(catalog.tags, detailRoot.tagId, &TagListItem::id);
    const auto group = std::ranges::find(catalog.groups, detailRoot.groupId, &TagGroupListItem::id);
    if (group == catalog.groups.end() && tag == catalog.tags.end()) {
        detailRoot = {};
        collapsedTags.clear();
        setTagScrollContent(*detail, nullptr);
        setDetailPanelExpanded(false);
        return;
    }

    auto *content = new QWidget;
    auto *rows = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceLg");
    rows->setContentsMargins(Theme::metric("spaceMd"), margin, margin, margin);
    rows->setSpacing(Theme::metric("spaceXs"));

    auto *heading = new QHBoxLayout;
    auto *title = new QLabel(group != catalog.groups.end() ? group->name : tag->name, content);
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    auto font = title->font();
    font.setPixelSize(Theme::metric("fontDetailTitle"));
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    title->setFont(font);
    heading->addWidget(title, 1);

    auto *actions = new QToolButton(content);
    actions->setIcon(Icons::get(Icons::Options));
    actions->setIconSize(Theme::iconSize("iconSmall"));
    actions->setAutoRaise(true);
    actions->setAccessibleName("Weitere Aktionen");
    actions->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(actions);
    actions->setMenu(menu);
    if (group != catalog.groups.end()) {
        addGroupActions(*menu, *group);
    } else {
        addTagActions(*menu, *tag);
    }
    heading->addWidget(actions, 0, Qt::AlignTop);

    auto *close = new QToolButton(content);
    close->setIcon(Icons::get(Icons::Close));
    close->setIconSize(Theme::iconSize("iconSmall"));
    close->setAutoRaise(true);
    close->setAccessibleName("Detailbereich schließen");
    heading->addWidget(close, 0, Qt::AlignTop);
    connect(close, &QToolButton::clicked, this, [this] { setTagDetails({}); });
    rows->addLayout(heading);

    if (group != catalog.groups.end()) {
        rows->addWidget(tagDetailNote(selectionModeLabel(group->allowMultiple), content));
    }
    if (!referenceStatus.isEmpty()) {
        rows->addWidget(tagDetailNote(referenceStatus, content));
    } else if (referencesByTag.isEmpty()) {
        rows->addWidget(tagDetailNote("Keine Zuordnungen", content));
    }

    if (group != catalog.groups.end()) {
        const auto tags = tagsByGroup.value(group->id);
        if (tags.empty()) {
            rows->addWidget(tagDetailNote("Keine Tags in dieser Gruppe", content));
        }
        addTagChildren(tags, *rows);
    } else {
        addTagContents(tag->id, *rows);
    }
    rows->addStretch();
    setTagScrollContent(*detail, content, true);
}

void SettingsView::addTagContents(const int tagId, QVBoxLayout &rows) {
    const auto references = referencesByTag.constFind(tagId);
    const auto children = tagsByParent.value(tagId);
    if (references != referencesByTag.cend()) {
        for (const auto &reference : *references) {
            addTagReference(reference, rows);
        }
        if (!children.empty()) {
            auto *separator = new QFrame(rows.parentWidget());
            separator->setFixedHeight(Theme::metric("borderWidth"));
            separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
            rows.addWidget(separator);
        }
    }
    addTagChildren(children, rows);
}

void SettingsView::addTagChildren(const std::vector<const TagListItem *> &children, QVBoxLayout &rows) {
    auto *content = rows.parentWidget();
    const int arrowSize = Theme::metric("iconStandard");
    const int gap = Theme::metric("spaceXs");
    for (const auto *tag : children) {
        auto *button = createTagButton(*tag, content);
        auto *heading = new QHBoxLayout;
        heading->setSpacing(gap);
        rows.addLayout(heading);
        if (!tagsByParent.contains(tag->id) && !referencesByTag.contains(tag->id)) {
            heading->addSpacing(arrowSize + gap);
            heading->addWidget(button);
            heading->addStretch();
            continue;
        }

        auto *expand = new QToolButton(content);
        expand->setFixedSize(arrowSize, arrowSize);
        expand->setAutoRaise(true);
        expand->setCheckable(true);
        expand->setArrowType(Qt::RightArrow);
        expand->setAccessibleName(QStringLiteral("Zweig für „%1“ ausklappen").arg(tag->name));
        heading->addWidget(expand);
        heading->addWidget(button);
        heading->addStretch();

        auto *branch = new QWidget(content);
        auto *branchRows = new QVBoxLayout(branch);
        branchRows->setContentsMargins(arrowSize + gap, 0, 0, 0);
        branchRows->setSpacing(gap);
        branch->hide();
        rows.addWidget(branch);

        connect(expand, &QToolButton::toggled, branch,
                [this, id = tag->id, name = tag->name, expand, branch, branchRows](const bool open) {
            if (open) {
                collapsedTags.remove(id);
                if (branchRows->count() == 0) {
                    addTagContents(id, *branchRows);
                }
            } else {
                collapsedTags.insert(id);
            }
            expand->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            expand->setAccessibleName(open ? QStringLiteral("Zweig für „%1“ einklappen").arg(name)
                                           : QStringLiteral("Zweig für „%1“ ausklappen").arg(name));
            branch->setVisible(open);
        });
        expand->setChecked(!collapsedTags.contains(tag->id));
    }
}

void SettingsView::addTagReference(const TagReference &reference, QVBoxLayout &rows) {
    auto *row = new QHBoxLayout;
    auto *content = rows.parentWidget();
    auto *text = new QVBoxLayout;
    text->setSpacing(0);
    auto *name = new QLabel(reference.name, content);
    name->setTextFormat(Qt::PlainText);
    name->setWordWrap(true);
    text->addWidget(name);
    const auto type = std::ranges::find(catalog.entityTypes, reference.entityTypeId, &TagTypeOption::id);
    if (type != catalog.entityTypes.end()) {
        text->addWidget(tagDetailNote(entityTypeLabel(*type), content));
    }
    row->addLayout(text, 1);
    auto *remove = createRemoveButton(content, QStringLiteral("Zuordnung entfernen – %1").arg(reference.name));
    connect(remove, &QToolButton::clicked, this, [this, reference] { removeTagReference(reference); });
    row->addWidget(remove, 0, Qt::AlignVCenter);
    rows.addLayout(row);
}

void SettingsView::removeTagReference(const TagReference &reference) {
    setCatalogEnabled(false);
    status->setText("Zuordnung wird entfernt …");
    status->show();
    apiClient.changeEntityTags(reference.entityId, reference.entityTypeId, {}, {reference.tagId}, *this,
                              [this, reference](const bool removed) {
        if (!removed) {
            finishSave(false, "Zuordnung konnte nicht entfernt werden.");
            return;
        }
        auto &references = referencesByTag[reference.tagId];
        std::erase_if(references, [id = reference.entityId](const TagReference &item) { return item.entityId == id; });
        if (references.empty()) {
            referencesByTag.remove(reference.tagId);
        }
        showTagDetails();
        status->hide();
        setCatalogEnabled(true);
    });
}

QPushButton *SettingsView::createTagButton(const TagListItem &tag, QWidget *parent) {
    QString label = tag.name;
    if (tag.entityTypeIds.empty()) {
        label += " (ohne Typzuordnung)";
    }
    auto *button = createCatalogButton(label, tag.isGlobal, parent);
    button->setIcon(Icons::get(Icons::Hashtag));
    button->setCursor(Qt::PointingHandCursor);
    if (tag.isSystem) {
        const auto description = QStringLiteral("System-Tag mit einstellbaren Entitätstypen");
        button->setToolTip(description);
        button->setAccessibleDescription(description);
    }
    connect(button, &QPushButton::clicked, this, [this, id = tag.id] { setTagDetails({.tagId = id}); });
    addTagActions(*button, tag);
    return button;
}

QPushButton *SettingsView::createGroupButton(const TagGroupListItem &group, QWidget *parent) {
    auto *button = createCatalogButton(group.name, group.isGlobal, parent);
    button->setIcon(Icons::get(Icons::Category));
    button->setCursor(Qt::PointingHandCursor);
    connect(button, &QPushButton::clicked, this, [this, id = group.id] { setTagDetails({.groupId = id}); });
    addGroupActions(*button, group);
    return button;
}

void SettingsView::addTagActions(QWidget &target, const TagListItem &tag) {
    if (tag.isSystem) {
        auto *editTypes = new QAction(Icons::get(Icons::Edit), "Entitätstypen bearbeiten", &target);
        target.addAction(editTypes);
        connect(editTypes, &QAction::triggered, this, [this, tag] { editSystemTagTypes(tag); });
        return;
    }

    auto *edit = new QAction(Icons::get(Icons::Edit), "Bearbeiten", &target);
    target.addAction(edit);
    connect(edit, &QAction::triggered, this, [this, tag] { editTag(tag); });
    addChildTagAction(target, {.tagId = tag.id});
    addDeleteAction(target, {.tagId = tag.id}, tag.name);
}

void SettingsView::addGroupActions(QWidget &target, const TagGroupListItem &group) {
    auto *edit = new QAction(Icons::get(Icons::Edit), "Bearbeiten", &target);
    target.addAction(edit);
    connect(edit, &QAction::triggered, this, [this, group] { editTagGroup(group); });
    addChildTagAction(target, {.groupId = group.id});
    addDeleteAction(target, {.groupId = group.id}, group.name);
}

void SettingsView::addChildTagAction(QWidget &target, const TagParent parent) {
    auto *add = new QAction(Icons::get(Icons::Add), "Tag unterordnen", &target);
    target.addAction(add);
    connect(add, &QAction::triggered, this, [this, parent] {
        TagListItem child;
        child.parentId = parent.tagId;
        child.tagGroupId = parent.groupId;
        editTag(std::move(child));
    });
}

void SettingsView::addDeleteAction(QWidget &target, const TagParent entry, const QString &name) {
    auto *remove = new QAction(Icons::get(Icons::Delete), "Löschen", &target);
    remove->setEnabled(entry.groupId ? !tagsByGroup.contains(entry.groupId) : !tagsByParent.contains(entry.tagId));
    target.addAction(remove);
    connect(remove, &QAction::triggered, this, [this, entry, name] {
        const auto title = entry.groupId ? QStringLiteral("Gruppe löschen") : QStringLiteral("Tag löschen");
        if (QMessageBox::question(this, title, QStringLiteral("„%1“ löschen?").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }

        setCatalogEnabled(false);
        status->setText(entry.groupId ? "Gruppe wird gelöscht …" : "Tag wird gelöscht …");
        status->show();
        const auto finished = [this, entry](const bool deleted) {
            finishSave(deleted, entry.groupId ? "Gruppe konnte nicht gelöscht werden."
                                             : "Tag konnte nicht gelöscht werden.");
        };
        if (entry.groupId) {
            apiClient.deleteTagGroup(entry.groupId, *this, finished);
        } else {
            apiClient.deleteTag(entry.tagId, *this, finished);
        }
    });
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
    parentSearch->setStyleSheet(Theme::style(Theme::searchField));
    parentSearch->setPlaceholderText("Nach Tags oder Gruppen suchen");
    form->addRow("Suche", parentSearch);
    auto *parentChoice = new QComboBox(&dialog);
    parentChoice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    parentChoice->setMinimumContentsLength(25);
    form->addRow("Übergeordnetes Tag oder Gruppe", parentChoice);

    const bool inheritsTypes = tag.parentId || tag.tagGroupId;
    const auto typeChecks = createTypeChecks(dialog, catalog.entityTypes,
                                             inheritsTypes ? std::vector<int>{} : tag.entityTypeIds);
    form->addRow("Entitätstypen", typeChecks.area);
    const auto selectedParent = [parentChoice] {
        return TagParent{parentChoice->currentData().toInt(), parentChoice->currentData(groupParentRole).toInt()};
    };

    QHash<int, int> parentById;
    QHash<QString, int> nameCounts;
    QHash<QString, int> groupNameCounts;
    for (const auto &candidate : catalog.tags) {
        parentById.insert(candidate.id, candidate.parentId);
        if (!candidate.isSystem) {
            ++nameCounts[candidate.name];
        }
    }
    for (const auto &group : catalog.groups) {
        ++groupNameCounts[group.name];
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
        const TagParent initialParent{tag.parentId, tag.parentId ? 0 : tag.tagGroupId};
        const auto selected = parentChoice->count() ? selectedParent() : initialParent;
        const auto types = inheritsTypes ? tag.entityTypeIds : typeChecks.selectedIds();
        const auto query = parentSearch->text().trimmed();
        const auto coversTypes = [&types](const std::vector<int> &candidateTypes) {
            return std::ranges::all_of(types, [&candidateTypes](const int id) {
                return std::ranges::find(candidateTypes, id) != candidateTypes.end();
            });
        };
        parentChoice->clear();
        parentChoice->addItem("Keine übergeordnete Zuordnung", 0);
        for (const auto &group : catalog.groups) {
            if (!group.entityTypeIds.empty() && !coversTypes(group.entityTypeIds)) {
                continue;
            }
            if (group.id == selected.groupId || group.name.contains(query, Qt::CaseInsensitive)) {
                const auto label = groupNameCounts.value(group.name) > 1
                    ? QStringLiteral("%1 (Gruppe #%2)").arg(group.name).arg(group.id)
                    : QStringLiteral("%1 (Gruppe)").arg(group.name);
                parentChoice->addItem(Icons::get(Icons::Category), label, 0);
                parentChoice->setItemData(parentChoice->count() - 1, group.id, groupParentRole);
            }
        }
        for (const auto &candidate : catalog.tags) {
            if (candidate.isSystem || !coversTypes(candidate.entityTypeIds) || isInOwnBranch(candidate.id)) {
                continue;
            }
            if (candidate.id == selected.tagId || candidate.name.contains(query, Qt::CaseInsensitive)) {
                const auto label = nameCounts.value(candidate.name) > 1
                    ? QStringLiteral("%1 (#%2)").arg(candidate.name).arg(candidate.id) : candidate.name;
                parentChoice->addItem(Icons::get(Icons::Hashtag), label, candidate.id);
            }
        }
        const int index = selected.groupId ? parentChoice->findData(selected.groupId, groupParentRole)
                                          : parentChoice->findData(selected.tagId);
        parentChoice->setCurrentIndex(std::max(0, index));
    };
    const auto updateTypeVisibility = [form, area = typeChecks.area, selectedParent] {
        form->setRowVisible(area, selectedParent() == TagParent{});
    };
    refreshParents();
    updateTypeVisibility();
    connect(parentSearch, &QLineEdit::textChanged, &dialog, refreshParents);
    connect(parentChoice, &QComboBox::currentIndexChanged, &dialog, updateTypeVisibility);
    for (const auto &[id, check] : typeChecks.checks) {
        connect(check, &QCheckBox::toggled, &dialog, refreshParents);
    }

    if (!acceptEditor(dialog, *name, tag.id != 0)) {
        return;
    }

    tag.name = name->text().trimmed();
    const auto parent = selectedParent();
    tag.parentId = parent.tagId;
    tag.tagGroupId = parent.groupId;
    tag.entityTypeIds = typeChecks.selectedIds();

    setCatalogEnabled(false);
    status->setText("Tag wird gespeichert …");
    status->show();
    apiClient.saveTag(tag, *this, [this](const bool saved) {
        finishSave(saved, "Tag konnte nicht gespeichert werden.");
    });
}

void SettingsView::editSystemTagTypes(TagListItem tag) {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Entitätstypen für #%1").arg(tag.name));
    auto *layout = new QVBoxLayout(&dialog);
    const auto typeChecks = createTypeChecks(dialog, catalog.entityTypes, tag.entityTypeIds);
    typeChecks.area->setAccessibleName("Entitätstypen");
    layout->addWidget(typeChecks.area);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }

    setCatalogEnabled(false);
    status->setText("Entitätstypen werden gespeichert …");
    status->show();
    apiClient.setSystemTagTypes(tag.id, typeChecks.selectedIds(), *this, [this](const bool saved) {
        finishSave(saved, "Entitätstypen konnten nicht gespeichert werden.");
    });
}

void SettingsView::editTagGroup(TagGroupListItem group) {
    QDialog dialog(this);
    dialog.setWindowTitle(group.id ? "Gruppe bearbeiten" : "Gruppe erstellen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *name = new QLineEdit(group.name, &dialog);
    form->addRow("Name", name);
    auto *mode = new QComboBox(&dialog);
    mode->addItem(selectionModeLabel(false), false);
    mode->addItem(selectionModeLabel(true), true);
    mode->setCurrentIndex(mode->findData(group.allowMultiple));
    form->addRow("Auswahlmodus", mode);
    const auto typeChecks = createTypeChecks(dialog, catalog.entityTypes, group.entityTypeIds);
    form->addRow("Entitätstypen", typeChecks.area);

    auto *hint = new QLabel("Ohne Typauswahl gilt die Gruppe für alle Entitätstypen.", &dialog);
    hint->setWordWrap(true);
    hint->setStyleSheet(Theme::style("color: ${textSecondary};"));
    layout->addWidget(hint);
    if (!acceptEditor(dialog, *name, group.id != 0)) {
        return;
    }

    group.name = name->text().trimmed();
    group.allowMultiple = mode->currentData().toBool();
    group.entityTypeIds = typeChecks.selectedIds();
    setCatalogEnabled(false);
    status->setText("Gruppe wird gespeichert …");
    status->show();
    apiClient.saveTagGroup(group, *this, [this](const bool saved) {
        finishSave(saved, "Gruppe konnte nicht gespeichert werden.");
    });
}
