#pragma once

#include <QColor>
#include <QIcon>
#include <QList>
#include <QString>

#include <vector>

struct TagAppearance {
    QColor color;
    int iconId = 0;
    QIcon icon;
};

struct TagListItem {
    int id = 0;
    QString name;
    QString description;
    int parentId = 0;
    int tagGroupId = 0;
    QString systemKey;
    int effectiveGroupId = 0;
    int sortOrder = 0;
    TagAppearance appearance;
};

struct TagGroupListItem {
    int id = 0;
    QString name;
    bool allowMultiple = true;
    bool isRating = false;
};

struct AssignedTag {
    int id;
    QString name;
    TagAppearance appearance;
    QString systemKey;
    bool isRating = false;
};

using AssignedTags = QList<AssignedTag>;

enum class TagClassificationRole { PrimaryClassification, Rating };

struct TagClassification {
    int entityTypeId;
    QString entityType;
    int tagGroupId;
    bool systemReserved;
};

struct TagCatalog {
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
    std::vector<TagClassification> primaryClassifications;
    std::vector<TagClassification> ratingClassifications;
};

struct TagReference {
    int tagId;
    int entityId;
    int entityTypeId;
    QString entityType;
    QString name;
};

struct TagCounts {
    qint64 usageCount = 0;
    qint64 coOccurrenceCount = 0;
};

struct EntityTagOptions {
    int entityTypeId = 0;
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
    std::vector<int> assignedTagIds;
};
