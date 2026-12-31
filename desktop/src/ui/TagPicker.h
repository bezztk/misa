#pragma once

#include "../models/Tag.h"

#include <QHash>
#include <QSet>
#include <QWidget>

class QLabel;
class QLayout;
class QToolButton;
class QVBoxLayout;

class TagPicker final : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Filter, Assignment };

    explicit TagPicker(Mode mode, QWidget *parent = nullptr);
    void setTags(const std::vector<TagListItem> &tags, const std::vector<TagGroupListItem> &groups,
                 QSet<int> selection);
    void setCounts(const QHash<int, TagCounts> &counts);
    const QSet<int> &selectedTagIds() const { return selected; }

signals:
    void selectionChanged();

private:
    using Tags = QList<const TagListItem *>;
    using TagChildren = QHash<int, Tags>;

    struct Option {
        QWidget *row;
        QToolButton *chip;
        QLabel *total;
        QLabel *shared;
        QToolButton *expansion;
        int groupId;
        QString name;
    };

    struct Siblings {
        QLayout *layout;
        QList<int> defaultOrder;
        QList<int> displayedOrder;
        bool isRating;
    };

    void addSection(QVBoxLayout &sections, const TagGroupListItem &group, const Tags &roots,
                    const TagChildren &children, const QSet<int> &expanded);
    void addOptions(QVBoxLayout &section, const Tags &tags, const TagChildren &children,
                    const TagGroupListItem &group, const QSet<int> &expanded, bool flow);
    void selectTag(int id, bool checked, bool exclusive);

    Mode mode;
    QVBoxLayout *layout;
    QWidget *content = nullptr;
    QSet<int> selected;
    QHash<int, Option> options;
    std::vector<Siblings> siblingRows;
};
