#include "EntityContextMenu.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QAction>
#include <QComboBox>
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
    QObject::connect(action, &QAction::triggered, &owner, std::move(entry.run), Qt::QueuedConnection);
    menu.insertAction(before, action);
    return action;
}

void showTagDialog(QWidget &owner, ApiClient &apiClient, const int entityId,
                   const EntityTagOptions &options) {
    auto *dialog = new QDialog(&owner);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Tags verwalten");
    dialog->resize(800, 800);
    auto *layout = new QVBoxLayout(dialog);
    auto *scroll = new QScrollArea(dialog);
    scroll->setAccessibleName("Tags");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);
    auto *fields = new QWidget(scroll);
    auto *sections = new QVBoxLayout(fields);
    sections->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
    sections->setSpacing(Theme::metric("spaceLg"));
    scroll->setWidget(fields);
    scroll->setObjectName("entityTagScroll");
    scroll->viewport()->setObjectName("entityTagViewport");
    fields->setObjectName("entityTagFields");
    scroll->setStyleSheet(Theme::style(R"(
        QScrollArea#entityTagScroll, QWidget#entityTagViewport, QWidget#entityTagFields {
            background: transparent;
        }
    )") + ChipStyle::tagButtonStyle());

    QHash<int, std::vector<const TagListItem *>> tagsByGroup;
    for (const auto &tag : options.tags) {
        if (!tag.isSystem) {
            tagsByGroup[tag.effectiveGroupId].push_back(&tag);
        }
    }
    for (auto &tags : tagsByGroup) {
        std::ranges::stable_sort(tags, [](const auto *left, const auto *right) {
            return ChipStyle::tagDisplayOrder(*left, *right);
        });
    }

    std::vector<std::pair<int, QToolButton *>> chips;
    std::vector<std::pair<QComboBox *, int>> dropdowns;
    const QIcon tagIcon = Icons::get(Icons::Hashtag);
    const auto addChips = [&](QVBoxLayout &section, const std::vector<const TagListItem *> &tags) {
        auto *row = new FlowLayout;
        for (const auto *tag : tags) {
            auto *chip = new QToolButton(fields);
            chip->setProperty("tagChip", true);
            chip->setProperty("globalTag", tag->isGlobal);
            chip->setText(QString(tag->name).replace(u'&', QStringLiteral("&&")));
            chip->setIcon(tagIcon);
            chip->setIconSize(Theme::iconSize("iconSmall"));
            chip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            chip->setAccessibleName(tag->name);
            chip->setCheckable(true);
            chip->setChecked(std::ranges::contains(options.assignedTagIds, tag->id));
            chip->setFocusPolicy(Qt::StrongFocus);
            row->addWidget(chip);
            chips.emplace_back(tag->id, chip);
        }
        section.addLayout(row);
    };
    if (const auto ungrouped = tagsByGroup.constFind(0); ungrouped != tagsByGroup.cend()) {
        addChips(*sections, ungrouped.value());
    }
    auto groups = options.groups;
    std::ranges::stable_sort(groups, ChipStyle::tagDisplayOrder);
    for (const auto &group : groups) {
        const auto tags = tagsByGroup.constFind(group.id);
        if (tags == tagsByGroup.cend()) {
            continue;
        }
        auto *section = new QVBoxLayout;
        section->setSpacing(Theme::metric("spaceSm"));
        sections->addLayout(section);
        auto *heading = new QLabel(group.name, fields);
        heading->setTextFormat(Qt::PlainText);
        heading->setWordWrap(true);
        heading->setProperty("formLabel", true);
        section->addWidget(heading);
        if (group.allowMultiple) {
            addChips(*section, tags.value());
            continue;
        }

        auto *combo = new QComboBox(fields);
        combo->setAccessibleName(group.name);
        combo->setProperty(compactComboBoxProperty, true);
        combo->setMinimumHeight(Theme::metric("compactFieldHeight"));
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->addItem("Keine Auswahl", 0);
        for (const auto *tag : tags.value()) {
            combo->addItem(tagIcon, tag->name, tag->id);
            if (combo->currentIndex() == 0 && std::ranges::contains(options.assignedTagIds, tag->id)) {
                combo->setCurrentIndex(combo->count() - 1);
            }
        }
        section->addWidget(combo);
        dropdowns.emplace_back(combo, combo->currentIndex());
    }
    sections->addStretch();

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
                     [dialog, &apiClient, entityId, entityTypeId = options.entityTypeId,
                      chips = std::move(chips), dropdowns = std::move(dropdowns),
                      assigned = options.assignedTagIds, fields, buttons, status] {
        std::vector<int> added;
        std::vector<int> removed;
        const auto recordChange = [&](const int tagId, const bool selected) {
            if (selected != std::ranges::contains(assigned, tagId)) {
                auto &changed = selected ? added : removed;
                changed.push_back(tagId);
            }
        };
        for (const auto &[tagId, chip] : chips) {
            recordChange(tagId, chip->isChecked());
        }
        for (const auto &[combo, initialIndex] : dropdowns) {
            const int selected = combo->currentIndex();
            if (selected == initialIndex) {
                continue;
            }
            for (int index = 1; index < combo->count(); ++index) {
                recordChange(combo->itemData(index).toInt(), index == selected);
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
    dialog->open();
}

void addTagActions(QMenu &menu, QWidget &owner, ApiClient &apiClient, const int entityId,
                   QAction *edit, const bool showFavorite, EntityTagOptions options) {
    const auto favorite = std::ranges::find(options.tags, QStringLiteral("favorite"), &TagListItem::systemKey);
    const bool canFavorite = showFavorite && favorite != options.tags.end();
    const bool canManageTags = std::ranges::any_of(options.tags, [](const auto &tag) { return !tag.isSystem; });
    if (!canFavorite && !canManageTags) {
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
    if (canManageTags) {
        insertAction(menu, owner, {
            Icons::get(Icons::Hashtag), "Tags verwalten",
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
