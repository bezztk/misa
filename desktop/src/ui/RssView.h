#ifndef DESKTOP_RSSVIEW_H
#define DESKTOP_RSSVIEW_H

#include "ViewTemplate.h"
#include "../models/Rss.h"

#include <QSet>

#include <vector>

class ApiClient;
class QComboBox;
class QListWidget;
class QListWidgetItem;
class QPoint;
class SidebarNavigation;

class RssView final : public ViewTemplate {
public:
    explicit RssView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();

private:
    void openCreateFeedDialog();
    void renderNavigation();
    void updateFeedCounts();
    void renderArticles();
    void toggleArticle(QListWidgetItem *item);
    void openFeedDialog(const RssFeed &feed);
    void showNavigationContextMenu(int id, const QPoint &globalPosition);

    ApiClient &apiClient;
    std::vector<RssFeed> feeds;
    std::vector<RssEntry> entries;
    SidebarNavigation *navigation;
    QListWidget *articleList;
    QComboBox *articleFilter;
    QSet<QString> collapsedArticleGroups;
    QSet<int> expandedArticles;
};

#endif // DESKTOP_RSSVIEW_H
