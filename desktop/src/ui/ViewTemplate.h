#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include "../models/Tag.h"
#include "SidebarNavigation.h"

#include <QIcon>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>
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
    QString searchText() const;
    void setStatusText(const QString &text);
    void setStatusCount(qint64 count, const QString &singular, const QString &plural);

signals:
    void searchTextChanged(const QString &text);
    void sidebarEntryChanged(int id);
    void sidebarEntryMenuRequested(int id, const QPoint &globalPosition);
    void detailPanelToggled(bool expanded);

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

    QHBoxLayout &ensureToolbar();
    WorkspaceSplitter &ensureContentSplitter();
    void refreshPrimaryClassification(ApiClient &apiClient, int entityTypeId,
                                      const SidebarNavigation::Entry &allEntry, const QString &unclassifiedLabel);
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
    QSet<int> primaryClassificationTagIds;
    int classificationRevision = 0;
    Panel sidebar;
    Panel detailPanel;
    Panel filterPanel;
};

#endif // DESKTOP_VIEWTEMPLATE_H
