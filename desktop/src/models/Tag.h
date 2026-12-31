#pragma once

#include <QList>
#include <QString>

#include <vector>

struct TagTypeOption {
    int id = 0;
    QString name;
};

struct TagListItem {
    int id = 0;
    QString name;
    int parentId = 0;
    int tagGroupId = 0;
    bool isSystem = false;
    QString systemKey;
    int effectiveGroupId = 0;
    std::vector<int> entityTypeIds;
    bool isGlobal = false;
};

struct TagGroupListItem {
    int id = 0;
    QString name;
    bool allowMultiple = true;
    std::vector<int> entityTypeIds;
    bool isGlobal = false;
};

struct AssignedTag {
    QString name;
    bool isGlobal = false;
};

using AssignedTags = QList<AssignedTag>;

struct TagCatalog {
    std::vector<TagTypeOption> entityTypes;
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
};

struct TagReference {
    int tagId;
    int entityId;
    int entityTypeId;
    QString name;
};

struct EntityTagOptions {
    int entityTypeId = 0;
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
    std::vector<int> assignedTagIds;
};
