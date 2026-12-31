#pragma once

#include "../models/Tag.h"
#include "ViewTemplate.h"

#include <QHash>
#include <QSet>

#include <vector>

class ApiClient;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

class SettingsView final : public ViewTemplate {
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
    void showTagOverview();
    void setTagDetails(TagParent root);
    void loadTagReferences();
    void showTagDetails(const QString &referenceStatus = {});
    void addTagContents(int tagId, QVBoxLayout &rows);
    void addTagChildren(const std::vector<const TagListItem *> &children, QVBoxLayout &rows);
    void addTagReference(const TagReference &reference, QVBoxLayout &rows);
    void removeTagReference(const TagReference &reference);
    QPushButton *createTagButton(const TagListItem &tag, QWidget *parent);
    QPushButton *createGroupButton(const TagGroupListItem &group, QWidget *parent);
    void addTagActions(QWidget &target, const TagListItem &tag);
    void addGroupActions(QWidget &target, const TagGroupListItem &group);
    void addChildTagAction(QWidget &target, TagParent parent);
    void addDeleteAction(QWidget &target, TagParent entry, const QString &name);
    void editTag(TagListItem tag);
    void editTagGroup(TagGroupListItem group);
    void editTagClassification(int groupId, TagClassificationRole role);
    void showTagClassification(const TagCatalog &current, const TagGroupListItem &group, TagClassificationRole role);

    ApiClient &apiClient;
    QScrollArea *overview;
    QScrollArea *detail;
    QAction *createTagAction;
    QAction *createGroupAction;
    QPushButton *retryButton;
    QLabel *status;
    TagCatalog catalog;
    QHash<int, std::vector<const TagListItem *>> tagsByParent;
    QHash<int, std::vector<const TagListItem *>> tagsByGroup;
    QHash<int, std::vector<TagReference>> referencesByTag;
    QSet<int> collapsedTags;
    TagParent detailRoot;
    int referenceRequest = 0;
};
