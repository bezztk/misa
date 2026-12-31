#include "TagPicker.h"

#include "ChipStyle.h"
#include "ExpansionButton.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSizePolicy>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

QVBoxLayout *tagRows(QWidget &owner, const int indent = 0) {
    auto *layout = new QVBoxLayout(&owner);
    layout->setContentsMargins(indent, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceXs"));
    return layout;
}

QLabel *countBadge(QWidget &owner, const bool shared) {
    static const QString style = Theme::style(R"(
        QLabel {
            background: ${stateSelected};
            color: ${textSecondary};
            border-radius: ${radiusSm}px;
            padding: ${spaceTight}px ${spaceXs}px;
            font-size: ${fontCaption}px;
        }
        QLabel[shared="true"] { color: ${accent}; font-weight: ${fontWeightEmphasis}; }
    )");
    auto *badge = new QLabel(&owner);
    badge->setProperty("shared", shared);
    badge->setStyleSheet(style);
    badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    badge->hide();
    return badge;
}

} // namespace

TagPicker::TagPicker(const Mode mode, QWidget *parent) : QWidget(parent), mode(mode), layout(tagRows(*this)) {}

void TagPicker::setTags(const std::vector<TagListItem> &tags, const std::vector<TagGroupListItem> &groups,
                        QSet<int> selection) {
    QSet<int> expanded;
    for (auto option = options.cbegin(); option != options.cend(); ++option) {
        if (option->expansion && option->expansion->isChecked()) {
            expanded.insert(option.key());
        }
    }

    QHash<int, const TagListItem *> tagsById;
    for (const auto &tag : tags) {
        tagsById.insert(tag.id, &tag);
    }

    QHash<int, Tags> rootsByGroup;
    TagChildren children;
    for (const auto &tag : tags) {
        const auto *parent = tagsById.value(tag.parentId);
        if (parent && parent->effectiveGroupId == tag.effectiveGroupId) {
            children[parent->id].append(&tag);
        } else {
            rootsByGroup[tag.effectiveGroupId].append(&tag);
        }
    }
    selection.removeIf([&](const int id) { return !tagsById.contains(id); });
    if (!content) {
        for (const int id : selection) {
            auto *tag = tagsById.value(id);
            while (const auto *parent = tagsById.value(tag->parentId)) {
                if (parent->effectiveGroupId != tag->effectiveGroupId) {
                    break;
                }
                expanded.insert(parent->id);
                tag = parent;
            }
        }
    }

    selected = std::move(selection);
    options.clear();
    siblingRows.clear();
    delete content;
    content = new QWidget(this);
    auto *sections = tagRows(*content);
    sections->setSpacing(Theme::metric("spaceMd"));
    layout->addWidget(content);

    if (rootsByGroup.contains(0)) {
        addSection(*sections, {0, "Lose Tags"}, rootsByGroup.value(0), children, expanded);
    }
    auto orderedGroups = groups;
    std::ranges::stable_sort(orderedGroups, ChipStyle::tagDisplayOrder);
    for (const auto &group : orderedGroups) {
        if (const auto roots = rootsByGroup.constFind(group.id); roots != rootsByGroup.cend()) {
            addSection(*sections, group, roots.value(), children, expanded);
        }
    }
}

void TagPicker::addSection(QVBoxLayout &sections, const TagGroupListItem &group, const Tags &roots,
                            const TagChildren &children, const QSet<int> &expanded) {
    auto &section = addTagSection(sections, group.name);
    addOptions(section, roots, children, group, expanded);
}

void TagPicker::addOptions(QVBoxLayout &section, const Tags &tags, const TagChildren &children,
                            const TagGroupListItem &group, const QSet<int> &expanded) {
    auto ordered = tags;
    std::ranges::stable_sort(ordered, [](const auto *left, const auto *right) {
        return ChipStyle::tagDisplayOrder(*left, *right);
    });
    if (group.isRating) {
        std::ranges::stable_sort(ordered, {}, [](const auto *tag) { return tag->sortOrder; });
    }
    const auto branches = std::ranges::stable_partition(ordered, [&](const auto *tag) {
        return !children.contains(tag->id);
    });

    FlowLayout *leaves = nullptr;
    if (branches.begin() != ordered.begin()) {
        leaves = new FlowLayout;
        leaves->setRowSpacing(Theme::metric("spaceXs"));
        section.addLayout(leaves);
    }

    const int treeIndent = Theme::metric("spaceXl") + Theme::metric("spaceXs");

    QList<int> leafOrder;
    QList<int> branchOrder;
    for (const auto *tag : ordered) {
        auto *row = new QWidget(content);
        auto *rowLayout = tagRows(*row);
        auto *controls = new QHBoxLayout;
        controls->setSpacing(Theme::metric("spaceXs"));
        rowLayout->addLayout(controls);
        auto *chip = createTagChip(row, *tag, selected.contains(tag->id));
        QToolButton *expansion = nullptr;
        if (const auto branch = children.constFind(tag->id); branch != children.cend()) {
            const bool open = expanded.contains(tag->id);
            auto *button = new ExpansionButton(tag->name, open, row);
            expansion = button;
            auto *branchContent = new QWidget(row);
            auto *branchLayout = tagRows(*branchContent, treeIndent);
            addOptions(*branchLayout, branch.value(), children, group, expanded);
            rowLayout->addWidget(branchContent);
            controls->addWidget(button);
            branchContent->setVisible(open);
            connect(button, &QToolButton::toggled, branchContent, &QWidget::setVisible);
        }
        controls->addWidget(chip);
        auto *shared = countBadge(*row, true);
        auto *total = countBadge(*row, false);
        controls->addWidget(shared, 0, Qt::AlignVCenter);
        controls->addWidget(total, 0, Qt::AlignVCenter);
        if (expansion) {
            controls->addStretch();
            section.addWidget(row);
            branchOrder.append(tag->id);
        } else {
            leaves->addWidget(row);
            leafOrder.append(tag->id);
        }
        options.insert(tag->id, {row, chip, total, shared, expansion, group.id, tag->name});
        connect(chip, &QToolButton::clicked, this, [this, id = tag->id, exclusive = !group.allowMultiple](bool checked) {
            selectTag(id, checked, exclusive);
        });
    }
    if (leaves) {
        siblingRows.push_back({leaves, leafOrder, leafOrder, group.isRating});
    }
    if (!branchOrder.isEmpty()) {
        siblingRows.push_back({&section, branchOrder, branchOrder, group.isRating});
    }
}

void TagPicker::selectTag(const int id, const bool checked, const bool exclusive) {
    if (checked) {
        if (mode == Mode::Assignment && exclusive) {
            const int groupId = options.value(id).groupId;
            selected.removeIf([&](const int other) {
                const auto option = options.constFind(other);
                if (option->groupId != groupId) {
                    return false;
                }
                option->chip->setChecked(false);
                return true;
            });
        }
        selected.insert(id);
    } else {
        selected.remove(id);
    }
    emit selectionChanged();
}

void TagPicker::setCounts(const QHash<int, TagCounts> &counts) {
    for (auto option = options.cbegin(); option != options.cend(); ++option) {
        const auto count = counts.value(option.key());
        const auto total = germanUiLocale().toString(count.usageCount);
        QString details = QStringLiteral("Gesamt · %1").arg(total);
        option->total->setText(total);
        option->total->setToolTip(details);
        option->total->show();
        const bool hasShared = count.coOccurrenceCount > 0;
        if (hasShared) {
            const auto shared = germanUiLocale().toString(count.coOccurrenceCount);
            const auto sharedLabel = QStringLiteral("Gemeinsam · %1").arg(shared);
            option->shared->setText(shared);
            option->shared->setToolTip(sharedLabel);
            details = sharedLabel + u'\n' + details;
        }
        option->shared->setVisible(hasShared);
        option->chip->setToolTip(option->name + u'\n' + details);
        option->chip->setAccessibleDescription(details);
    }

    for (auto &siblings : siblingRows) {
        if (siblings.isRating) {
            continue;
        }
        auto order = siblings.defaultOrder;
        std::ranges::stable_sort(order, [&](const int left, const int right) {
            const auto a = counts.value(left);
            const auto b = counts.value(right);
            if (a.coOccurrenceCount != b.coOccurrenceCount) {
                return a.coOccurrenceCount > b.coOccurrenceCount;
            }
            return a.usageCount > b.usageCount;
        });
        if (order != siblings.displayedOrder) {
            for (const int id : order) {
                siblings.layout->removeWidget(options.value(id).row);
            }
            for (const int id : order) {
                siblings.layout->addWidget(options.value(id).row);
            }
            siblings.displayedOrder = std::move(order);
        }
    }
}
