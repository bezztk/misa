#pragma once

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
    std::vector<int> entityTypeIds;
};

struct TagGroupListItem {
    int id = 0;
    QString name;
    bool allowMultiple = true;
    std::vector<int> entityTypeIds;
};

struct TagCatalog {
    std::vector<TagTypeOption> entityTypes;
    std::vector<TagListItem> tags;
    std::vector<TagGroupListItem> groups;
};
