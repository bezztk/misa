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
    void loadTags();
    void showTagSections();
    void toggleTagDetails(int tagId);
    void showTagDetails();
    void addTagChildren(int parentId, QVBoxLayout &rows);
    QPushButton *createTagButton(const TagListItem &tag, QWidget *parent);
    void editTag(TagListItem tag);

    ApiClient &apiClient;
    WorkspaceSplitter *tagPanes;
    QScrollArea *overview;
    QScrollArea *detail;
    QPushButton *createButton;
    QPushButton *retryButton;
    QLabel *status;
    TagCatalog catalog;
    QHash<int, std::vector<const TagListItem *>> tagsByParent;
    QSet<int> expandedTags;
    int detailRootId = 0;
};
