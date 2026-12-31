#pragma once

#include <QList>
#include <QString>

#include <vector>

struct TagListItem {
    int id = 0;
    QString name;
    int parentId = 0;
    int tagGroupId = 0;
    QString systemKey;
    int effectiveGroupId = 0;
};

struct TagGroupListItem {
    int id = 0;
    QString name;
    bool allowMultiple = true;
};

struct AssignedTag {
    int id;
    QString name;
};

using AssignedTags = QList<AssignedTag>;

struct PrimaryTagClassification {
    int entityTypeId;
    QString entityType;
    int tagGroupId;
    bool systemReserved;
};

struct TagCatalog {
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
    std::vector<PrimaryTagClassification> primaryClassifications;
};

struct TagReference {
    int tagId;
    int entityId;
    int entityTypeId;
    QString entityType;
    QString name;
};

struct EntityTagOptions {
    int entityTypeId = 0;
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
    std::vector<int> assignedTagIds;
};
