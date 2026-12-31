#include "EntityContextMenu.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QAction>
#include <QButtonGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPoint>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

QAction *insertAction(QMenu &menu, QWidget &owner, EntityContextMenu::Action entry, QAction *before = nullptr) {
    if (!entry.children.empty()) {
        auto *submenu = new QMenu(entry.label, &menu);
        submenu->setIcon(entry.icon);
        for (auto &child : entry.children) {
            insertAction(*submenu, owner, std::move(child));
        }
        auto *action = menu.insertMenu(before, submenu);
        action->setEnabled(entry.enabled);
        return action;
    }
    auto *action = new QAction(entry.icon, entry.label, &menu);
    action->setEnabled(entry.enabled);
    if (entry.checked) {
        action->setCheckable(true);
        action->setChecked(*entry.checked);
    }
    QObject::connect(action, &QAction::triggered, &owner, std::move(entry.run), Qt::QueuedConnection);
    menu.insertAction(before, action);
    return action;
}

void showTagDialog(QWidget &owner, ApiClient &apiClient, const int entityId,
                   const EntityTagOptions &options) {
    auto *dialog = new QDialog(&owner);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Tags verwalten");
    dialog->resize(480, 640);
    auto *layout = new QVBoxLayout(dialog);
    auto *scroll = createTagScrollArea(dialog);
    scroll->setAccessibleName("Tags");
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll, 1);
    auto *fields = new QWidget(scroll);
    auto *sections = new QVBoxLayout(fields);
    const int padding = Theme::metric("spaceXl");
    sections->setContentsMargins(padding, padding, padding, padding);
    sections->setSpacing(Theme::metric("spaceSm"));
    scroll->setWidget(fields);
    fields->setAutoFillBackground(false);

    QHash<int, std::vector<const TagListItem *>> tagsByGroup;
    for (const auto &tag : options.tags) {
        tagsByGroup[tag.effectiveGroupId].push_back(&tag);
    }
    for (auto &tags : tagsByGroup) {
        std::ranges::stable_sort(tags, [](const auto *left, const auto *right) {
            return ChipStyle::tagDisplayOrder(*left, *right);
        });
    }

    std::vector<std::pair<int, QToolButton *>> chips;
    const auto addChips = [&](FlowLayout &row, const std::vector<const TagListItem *> &tags, const bool allowMultiple) {
        auto *selection = allowMultiple ? nullptr : new QButtonGroup(fields);
        if (selection) {
            selection->setExclusive(false);
            QObject::connect(selection, &QButtonGroup::buttonClicked, fields, [selection](QAbstractButton *clicked) {
                if (clicked->isChecked()) {
                    for (auto *button : selection->buttons()) {
                        if (button != clicked) {
                            button->setChecked(false);
                        }
                    }
                }
            });
        }
        for (const auto *tag : tags) {
            auto *chip = createTagChip(fields, *tag, std::ranges::contains(options.assignedTagIds, tag->id));
            row.addWidget(chip);
            if (selection) {
                selection->addButton(chip);
            }
            chips.emplace_back(tag->id, chip);
        }
    };
    if (const auto ungrouped = tagsByGroup.constFind(0); ungrouped != tagsByGroup.cend()) {
        addChips(addTagSection(*sections, "Lose Tags"), ungrouped.value(), true);
    }
    auto groups = options.groups;
    std::ranges::stable_sort(groups, ChipStyle::tagDisplayOrder);
    for (const auto &group : groups) {
        const auto tags = tagsByGroup.find(group.id);
        if (tags != tagsByGroup.end()) {
            if (group.isRating) {
                std::ranges::stable_sort(tags.value(), {}, [](const auto *tag) { return tag->sortOrder; });
            }
            addChips(addTagSection(*sections, group.name), tags.value(), group.allowMultiple);
        }
    }
    sections->addStretch(1);

    auto *status = new QLabel(dialog);
    status->setWordWrap(true);
    status->setContentsMargins(padding, 0, padding, padding);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog,
                     [dialog, &apiClient, entityId, entityTypeId = options.entityTypeId,
                      chips = std::move(chips),
                      assigned = options.assignedTagIds, fields, buttons, status] {
        std::vector<int> added;
        std::vector<int> removed;
        for (const auto &[tagId, chip] : chips) {
            const bool selected = chip->isChecked();
            if (selected != std::ranges::contains(assigned, tagId)) {
                auto &changed = selected ? added : removed;
                changed.push_back(tagId);
            }
        }
        if (added.empty() && removed.empty()) {
            dialog->accept();
            return;
        }
        status->hide();
        buttons->setEnabled(false);
        fields->setEnabled(false);
        apiClient.changeEntityTags(entityId, entityTypeId, added, removed, *dialog,
                                   [dialog, fields, buttons, status](const bool saved) {
            if (saved) {
                dialog->accept();
                return;
            }
            status->setText("Tags konnten nicht gespeichert werden.");
            status->show();
            buttons->setEnabled(true);
            fields->setEnabled(true);
        });
    });
    prepareFormDialog(*dialog, *buttons);
    layout->setContentsMargins(0, 0, 0, 0);
    dialog->open();
}

void addTagActions(QMenu &menu, QWidget &owner, ApiClient &apiClient, const int entityId,
                   QAction *edit, const bool showFavorite, EntityTagOptions options) {
    const auto favorite = std::ranges::find(options.tags, QStringLiteral("favorite"), &TagListItem::systemKey);
    const bool canFavorite = showFavorite && favorite != options.tags.end();
    if (options.tags.empty()) {
        return;
    }
    auto *standardGroupEnd = menu.actions().value(edit ? 1 : 0);
    if (!edit && standardGroupEnd) {
        standardGroupEnd = menu.insertSeparator(standardGroupEnd);
    }
    if (canFavorite) {
        const bool assigned = std::ranges::contains(options.assignedTagIds, favorite->id);
        insertAction(menu, owner, {
            Icons::get(Icons::Like), assigned ? "Favorit entfernen" : "Als Favorit markieren",
            [&owner, &apiClient, entityId, entityTypeId = options.entityTypeId, tagId = favorite->id, assigned] {
                std::vector<int> added;
                std::vector<int> removed;
                auto &changed = assigned ? removed : added;
                changed.push_back(tagId);
                apiClient.changeEntityTags(entityId, entityTypeId, added, removed, owner, [&owner](const bool saved) {
                    if (!saved) {
                        QMessageBox::warning(&owner, "Favorit", "Favorit konnte nicht geändert werden.");
                    }
                });
            }
        }, edit ? edit : standardGroupEnd);
    }
    insertAction(menu, owner, {
        Icons::get(Icons::Hashtag), "Tags verwalten",
        [&owner, &apiClient, entityId, options = std::move(options)] {
            showTagDialog(owner, apiClient, entityId, options);
        }
    }, standardGroupEnd);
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
        [menu, &owner, &apiClient, entityId, entityTypeId, position, hasInitialActions, edit,
         showFavorite = actions.showFavorite](
            std::optional<EntityTagOptions> options) {
        if (options && options->entityTypeId == entityTypeId) {
            addTagActions(*menu, owner, apiClient, entityId, edit, showFavorite, std::move(*options));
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
