#include "EntityContextMenu.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "resources/Icons.h"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPoint>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

QAction *insertAction(QMenu &menu, QWidget &owner, EntityContextMenu::Action entry, QAction *before = nullptr) {
    auto *action = new QAction(entry.icon, entry.label, &menu);
    action->setEnabled(entry.enabled);
    QObject::connect(action, &QAction::triggered, &owner, std::move(entry.run), Qt::QueuedConnection);
    menu.insertAction(before, action);
    return action;
}

void showTagDialog(QWidget &owner, ApiClient &apiClient, const int entityId,
                   const EntityTagOptions &options) {
    auto *dialog = new QDialog(&owner);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Tags verwalten");
    auto *layout = new QVBoxLayout(dialog);
    auto *tree = new QTreeWidget(dialog);
    tree->setHeaderHidden(true);
    tree->setAccessibleName("Tags");
    layout->addWidget(tree);

    QHash<int, QTreeWidgetItem *> groups;
    QSet<int> singleSelectionGroups;
    for (const auto &group : options.groups) {
        groups.insert(group.id, new QTreeWidgetItem(tree, {group.name}));
        if (!group.allowMultiple) {
            singleSelectionGroups.insert(group.id);
        }
    }

    QHash<int, QTreeWidgetItem *> items;
    for (const auto &tag : options.tags) {
        if (!tag.isSystem) {
            auto *item = new QTreeWidgetItem({tag.name});
            item->setData(0, Qt::UserRole, tag.effectiveGroupId);
            item->setCheckState(0, std::ranges::contains(options.assignedTagIds, tag.id)
                ? Qt::Checked : Qt::Unchecked);
            items.insert(tag.id, item);
        }
    }
    for (const auto &tag : options.tags) {
        if (auto *item = items.value(tag.id)) {
            if (auto *parent = items.value(tag.parentId, groups.value(tag.tagGroupId))) {
                parent->addChild(item);
            } else {
                tree->addTopLevelItem(item);
            }
        }
    }
    tree->sortItems(0, Qt::AscendingOrder);
    tree->expandAll();
    QObject::connect(tree, &QTreeWidget::itemChanged, dialog,
                     [tree, items, singleSelectionGroups](QTreeWidgetItem *item, const int column) {
        const int groupId = item->data(0, Qt::UserRole).toInt();
        if (column != 0 || item->checkState(0) != Qt::Checked || !singleSelectionGroups.contains(groupId)) {
            return;
        }
        const QSignalBlocker blocker(tree);
        for (auto *other : items) {
            if (other != item && other->data(0, Qt::UserRole).toInt() == groupId) {
                other->setCheckState(0, Qt::Unchecked);
            }
        }
    });

    auto *status = new QLabel(dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog,
                     [dialog, &apiClient, entityId, items, assigned = options.assignedTagIds, tree, buttons, status] {
        std::vector<int> added;
        std::vector<int> removed;
        for (auto item = items.cbegin(); item != items.cend(); ++item) {
            const bool checked = item.value()->checkState(0) == Qt::Checked;
            if (checked != std::ranges::contains(assigned, item.key())) {
                auto &changed = checked ? added : removed;
                changed.push_back(item.key());
            }
        }
        if (added.empty() && removed.empty()) {
            dialog->accept();
            return;
        }
        status->hide();
        buttons->setEnabled(false);
        tree->setEnabled(false);
        apiClient.changeEntityTags(entityId, added, removed, *dialog, [dialog, tree, buttons, status](const bool saved) {
            if (saved) {
                dialog->accept();
                return;
            }
            status->setText("Tags konnten nicht gespeichert werden.");
            status->show();
            buttons->setEnabled(true);
            tree->setEnabled(true);
        });
    });
    prepareFormDialog(*dialog, *buttons);
    dialog->open();
}

void addTagActions(QMenu &menu, QWidget &owner, ApiClient &apiClient, const int entityId,
                   QAction *edit, EntityTagOptions options) {
    const auto favorite = std::ranges::find(options.tags, QStringLiteral("favorite"), &TagListItem::systemKey);
    const bool canManageTags = std::ranges::any_of(options.tags, [](const auto &tag) { return !tag.isSystem; });
    if (favorite == options.tags.end() && !canManageTags) {
        return;
    }
    auto *standardGroupEnd = menu.actions().value(edit ? 1 : 0);
    if (!edit && standardGroupEnd) {
        standardGroupEnd = menu.insertSeparator(standardGroupEnd);
    }
    if (favorite != options.tags.end()) {
        const bool assigned = std::ranges::contains(options.assignedTagIds, favorite->id);
        insertAction(menu, owner, {
            Icons::get(Icons::Like), assigned ? "Favorit entfernen" : "Als Favorit markieren",
            [&owner, &apiClient, entityId, tagId = favorite->id, assigned] {
                std::vector<int> added;
                std::vector<int> removed;
                auto &changed = assigned ? removed : added;
                changed.push_back(tagId);
                apiClient.changeEntityTags(entityId, added, removed, owner, [&owner](const bool saved) {
                    if (!saved) {
                        QMessageBox::warning(&owner, "Favorit", "Favorit konnte nicht geändert werden.");
                    }
                });
            }
        }, edit ? edit : standardGroupEnd);
    }
    if (canManageTags) {
        insertAction(menu, owner, {
            Icons::get(Icons::Category), "Tags verwalten",
            [&owner, &apiClient, entityId, options = std::move(options)] {
                showTagDialog(owner, apiClient, entityId, options);
            }
        }, standardGroupEnd);
    }
}

} // namespace

void EntityContextMenu::popup(QWidget &owner, ApiClient &apiClient, const int entityTypeId, const int entityId,
                              const QPoint &position, Actions actions) {
    auto *menu = new QMenu(&owner);
    QObject::connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    QAction *edit = nullptr;
    if (actions.edit) {
        edit = insertAction(*menu, owner, {Icons::get(Icons::Edit), "Bearbeiten", std::move(actions.edit)});
        if (!actions.extra.empty() || actions.remove) {
            menu->addSeparator();
        }
    }
    for (auto &entry : actions.extra) {
        insertAction(*menu, owner, std::move(entry));
    }
    if (actions.remove) {
        if (!actions.extra.empty()) {
            menu->addSeparator();
        }
        insertAction(*menu, owner, {Icons::get(Icons::Delete), "Löschen", std::move(actions.remove)});
    }

    const bool hasInitialActions = !menu->isEmpty();
    if (hasInitialActions) {
        menu->popup(position);
    }
    apiClient.getEntityTagOptions(entityId, *menu,
        [menu, &owner, &apiClient, entityId, entityTypeId, position, hasInitialActions, edit](
            std::optional<EntityTagOptions> options) {
        if (options && options->entityTypeId == entityTypeId) {
            addTagActions(*menu, owner, apiClient, entityId, edit, std::move(*options));
        }
        if (!hasInitialActions) {
            if (menu->isEmpty()) {
                menu->deleteLater();
            } else {
                menu->popup(position);
            }
        }
    });
}
