#ifndef DESKTOP_CONTEXTVIEW_H
#define DESKTOP_CONTEXTVIEW_H

#include "../models/Context.h"
#include "../models/DomainNode.h"
#include "../models/Idea.h"
#include "../models/Task.h"

#include <QSet>
#include <QWidget>

#include <optional>
#include <utility>
#include <vector>

class ApiClient;
class QListWidget;
class QPoint;
class QScrollArea;
class QHBoxLayout;
class QVBoxLayout;

class ContextView final : public QWidget {
    Q_OBJECT

public:
    explicit ContextView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();
    void showContext(int id);

signals:
    void openTaskRequested(int id);
    void openIdeaRequested(int id);
    void openDomainNodeRequested(int id, const QString &title);

private:
    void renderNavigation();
    void showNavigationContextMenu(const QPoint &position);
    void renderContent();
    void addContextHeader(const Context *context);
    void populateDetails(QVBoxLayout &layout, const Context *context);
    void addGoal(QVBoxLayout &layout, const Context &context, const Goal &goal);
    void populateEntries(QVBoxLayout &layout, const Context *context, const Goal *goal);
    void addGoalActions(QHBoxLayout &row, const Context &context, int entityId, const QString &name, bool inContext);
    void openContextDialog(std::optional<Context> context);
    void openGoalDialog(int contextId, std::optional<Goal> goal);

    ApiClient &apiClient;
    QListWidget *navigation;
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
