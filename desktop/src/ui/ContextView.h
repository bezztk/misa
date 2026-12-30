#ifndef DESKTOP_CONTEXTVIEW_H
#define DESKTOP_CONTEXTVIEW_H

#include "ViewTemplate.h"
#include "../models/Context.h"
#include "../models/DomainNode.h"
#include "../models/Idea.h"
#include "../models/Task.h"

#include <QSet>

#include <optional>
#include <utility>
#include <vector>

class ApiClient;
class QPoint;
class QScrollArea;
class QVBoxLayout;
class SidebarNavigation;

class ContextView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit ContextView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showContext(int id);

private:
    void openCreateDialog();
    void renderNavigation();
    void showNavigationContextMenu(int id, const QPoint &globalPosition);
    qint64 unassignedEntryCount() const;
    void renderContent();
    void addContextHeader(const Context *context);
    void populateDetails(QVBoxLayout &layout, const Context *context);
    void addGoal(QVBoxLayout &layout, const Context &context, const Goal &goal);
    void populateEntries(QVBoxLayout &layout, const Context *context, const Goal *goal);
    void openContextDialog(std::optional<Context> context);
    void openGoalDialog(int contextId, std::optional<Goal> goal);

    ApiClient &apiClient;
    SidebarNavigation *navigation;
    QScrollArea *scroll;
    QVBoxLayout *contentLayout;
    QSet<std::pair<int, int>> collapsedNotes;
    QSet<int> collapsedGoals;
    QSet<int> showCompletedGoals;
    std::vector<Task> tasks;
    std::vector<DomainNode> domainNodes;
    std::vector<Idea> ideas;
};

#endif // DESKTOP_CONTEXTVIEW_H
