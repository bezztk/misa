#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include "../models/Tag.h"
#include "SidebarNavigation.h"

#include <QHash>
#include <QIcon>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

class ApiClient;
class QAbstractScrollArea;
class QAction;
class CollapsiblePanel;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class TagPicker;
class WorkspaceSplitter;

class ViewTemplate : public QWidget {
    Q_OBJECT

public:
    struct ToolbarAction {
        QString label;
        std::function<void()> run;
        QIcon icon = {};
    };

    struct ViewOption {
        QString label;
        QIcon icon;
    };

    explicit ViewTemplate(const QString &searchLabel = {},
                          std::initializer_list<ToolbarAction> actions = {}, QWidget *parent = nullptr);
    void addContentWidget(QWidget *widget, QAbstractScrollArea *statusArea = nullptr);
    void addViewSelector(QStackedWidget &pages, std::initializer_list<ViewOption> options);
    void addSidebar(QWidget *widget, int initialWidth = 0);
    void addDetailPanel(QWidget *widget, int initialDetailPercent = 0);
    void addFilterPanel(QWidget *widget);
    void addTagFilters(ApiClient &apiClient, QWidget *viewFilters = nullptr);
    template <typename Entries, typename TagProjection>
    void setTagFilterEntries(const Entries &entries, TagProjection tagsForEntry) {
        std::vector<QList<int>> tagIdsByEntry;
        tagIdsByEntry.reserve(entries.size());
        for (const auto &entry : entries) {
            auto &ids = tagIdsByEntry.emplace_back();
            for (const AssignedTag &tag : std::invoke(tagsForEntry, entry)) {
                ids.append(tag.id);
            }
        }
        setTagFilterEntries(std::move(tagIdsByEntry));
    }
    bool matchesTagFilters(const AssignedTags &tags) const;
    QString searchText() const;
    void setStatusText(const QString &text);
    void setStatusCount(qint64 count, const QString &singular, const QString &plural);

signals:
    void searchTextChanged(const QString &text);
    void sidebarEntryChanged(int id);
    void sidebarEntryMenuRequested(int id, const QPoint &globalPosition);
    void detailPanelToggled(bool expanded);
    void tagFiltersChanged();
    void tagCatalogUpdated(const TagCatalog &catalog);

protected:
    enum class StatusPosition { BottomRight, TopRight };

    bool eventFilter(QObject *watched, QEvent *event) override;
    QComboBox &addViewSelector(std::initializer_list<ViewOption> options);
    void addToolbarAction(QAction &action);
    void addToolbarAction(const ToolbarAction &action);
    void setStatusPosition(StatusPosition position);
    void setStatusScrollArea(QAbstractScrollArea &area);
    void clearSearch();
    void restoreSearch(const QString &label, const QString &text);
    void setSearchVisible(bool visible);
    void addSidebarNavigation(const QString &name);
    void addPrimaryClassificationSidebar(ApiClient &apiClient, int entityTypeId, const QString &name,
                                         const QString &allLabel, const QIcon &allIcon = {},
                                         const QString &unclassifiedLabel = {});
    void setSidebarEntries(const std::vector<SidebarNavigation::Entry> &entries);
    void setSidebarEntryCount(int id, qint64 count);
    void selectSidebarEntry(int id);
    bool matchesPrimaryClassification(const AssignedTags &tags) const;
    void setTagFilterEntries(std::vector<QList<int>> tagIdsByEntry);
    bool hasActiveTagFilters() const { return !tagFilterClauses.empty(); }
    void clearTagFilters();
    std::vector<QList<int>> assignedTagFilterClauses() const;
    void setSidebarAvailable(bool available);
    void setSidebarExpanded(bool expanded);
    void setDetailPanelAvailable(bool available);
    void setDetailPanelEnabled(bool enabled);
    void setDetailPanelExpanded(bool expanded);
    bool isDetailPanelExpanded() const;
    void setFilterPanelAvailable(bool available);

private:
    struct Panel {
        CollapsiblePanel *widget = nullptr;
        QToolButton *button = nullptr;
    };

    struct PrimaryClassificationSidebar {
        int entityTypeId;
        SidebarNavigation::Entry allEntry;
        QString unclassifiedLabel;
    };

    QHBoxLayout &ensureToolbar();
    WorkspaceSplitter &ensureContentSplitter();
    void watchTagCatalog(ApiClient &apiClient);
    void refreshPrimaryClassification();
    void refreshTagFilters(bool keepSelection = true);
    void updateTagFilterSelection();
    static void setPanelAvailable(const Panel &panel, bool available);
    static QRect statusScrollRect(const QAbstractScrollArea &area);
    void updateStatusGeometry();

    QVBoxLayout *viewLayout;
    QHBoxLayout *bodyLayout;
    QWidget *contentArea;
    QVBoxLayout *contentLayout;
    QLabel *statusLabel;
    StatusPosition statusPosition = StatusPosition::BottomRight;
    QPointer<QAbstractScrollArea> statusScrollArea;
    WorkspaceSplitter *contentSplitter = nullptr;
    QHBoxLayout *toolbarLayout = nullptr;
    QComboBox *viewSelector = nullptr;
    QMenu *actionsMenu = nullptr;
    QLineEdit *searchField = nullptr;
    SidebarNavigation *sidebarNavigation = nullptr;
    std::optional<PrimaryClassificationSidebar> primaryClassification;
    QSet<int> primaryClassificationTagIds;
    std::optional<TagCatalog> tagCatalog;
    int tagCatalogRevision = 0;
    TagPicker *tagFilterPicker = nullptr;
    bool hasViewFilters = false;
    std::vector<QList<int>> tagFilterEntries;
    std::vector<QSet<int>> expandedTagFilterEntries;
    QHash<int, int> tagFilterGroups;
    QHash<int, QList<int>> tagFilterAncestors;
    QHash<int, TagCounts> tagFilterTotals;
    std::vector<QSet<int>> tagFilterClauses;
    Panel sidebar;
    Panel detailPanel;
    Panel filterPanel;
};

#endif // DESKTOP_VIEWTEMPLATE_H
