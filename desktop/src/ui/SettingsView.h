#pragma once

#include "../models/Tag.h"

#include <QHash>
#include <QSet>
#include <QWidget>

#include <vector>

class ApiClient;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class WorkspaceSplitter;

class SettingsView final : public QWidget {
public:
    explicit SettingsView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    struct TagParent {
        int tagId = 0;
        int groupId = 0;
        bool operator==(const TagParent &) const = default;
    };

    void loadTags();
    void setCatalogEnabled(bool enabled);
    void finishSave(bool saved, const QString &failureMessage);
    void showTagSections();
    void setTagDetails(TagParent root);
    void showTagDetails();
    void addTagChildren(const std::vector<const TagListItem *> &children, QVBoxLayout &rows);
    QPushButton *createTagButton(const TagListItem &tag, QWidget *parent);
    QPushButton *createGroupButton(const TagGroupListItem &group, QWidget *parent);
    void addChildTagAction(QPushButton &button, TagParent parent);
    void addDeleteAction(QPushButton &button, TagParent entry, const QString &name);
    void editTag(TagListItem tag);
    void editSystemTagTypes(TagListItem tag);
    void editTagGroup(TagGroupListItem group);

    ApiClient &apiClient;
    WorkspaceSplitter *tagPanes;
    QScrollArea *overview;
    QScrollArea *detail;
    QPushButton *createButton;
    QPushButton *newGroupButton;
    QPushButton *retryButton;
    QLabel *status;
    TagCatalog catalog;
    QHash<int, std::vector<const TagListItem *>> tagsByParent;
    QHash<int, std::vector<const TagListItem *>> tagsByGroup;
    QSet<int> expandedTags;
    TagParent detailRoot;
};
