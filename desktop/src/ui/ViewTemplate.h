#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include <QIcon>
#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>

class QAction;
class QComboBox;
class QHBoxLayout;
class QLineEdit;
class QMenu;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class WorkspaceSplitter;

namespace Icons {
struct Resource;
}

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
    void addContentWidget(QWidget *widget);
    void addViewSelector(QStackedWidget &pages, std::initializer_list<ViewOption> options);
    void addSidebar(QWidget *widget, int initialWidth = 0);
    void addDetailPanel(QWidget *widget, int initialDetailPercent = 0);
    void addFilterPanel(QWidget *widget);
    QString searchText() const;

signals:
    void searchTextChanged(const QString &text);
    void detailPanelToggled(bool expanded);

protected:
    void addToolbarAction(QAction &action);
    void addToolbarAction(const ToolbarAction &action);
    void clearSearch();
    void restoreSearch(const QString &label, const QString &text);
    void setSearchVisible(bool visible);
    void setSidebarAvailable(bool available);
    void setDetailPanelAvailable(bool available);
    void setDetailPanelEnabled(bool enabled);
    void setDetailPanelExpanded(bool expanded);
    void setFilterPanelAvailable(bool available);

private:
    struct Panel {
        QWidget *widget = nullptr;
        QToolButton *button = nullptr;
        bool keepVisibleWhenCollapsed = false;
    };

    QHBoxLayout &ensureToolbar();
    WorkspaceSplitter &ensureContentSplitter();
    Panel addPanelToggle(QWidget *widget, const Icons::Resource &icon, const QString &showLabel,
                         const QString &hideLabel, bool expanded, bool keepVisibleWhenCollapsed = false);
    static void setPanelAvailable(const Panel &panel, bool available);

    QVBoxLayout *viewLayout;
    QHBoxLayout *bodyLayout;
    QWidget *contentArea;
    QVBoxLayout *contentLayout;
    WorkspaceSplitter *contentSplitter = nullptr;
    QHBoxLayout *toolbarLayout = nullptr;
    QComboBox *viewSelector = nullptr;
    QMenu *actionsMenu = nullptr;
    QLineEdit *searchField = nullptr;
    Panel sidebar;
    Panel detailPanel;
    Panel filterPanel;
};

#endif // DESKTOP_VIEWTEMPLATE_H
