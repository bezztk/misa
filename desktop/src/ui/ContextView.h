#ifndef DESKTOP_CONTEXTVIEW_H
#define DESKTOP_CONTEXTVIEW_H

#include "ViewTemplate.h"
#include "../models/CalendarEntry.h"
#include "../models/Context.h"
#include "../models/Idea.h"
#include "../models/Routine.h"
#include "../models/Task.h"

#include <QHash>

#include <optional>
#include <vector>

class ApiClient;
class QComboBox;
class QLabel;
class QListWidget;
class QPoint;
class SidebarNavigation;

class ContextView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit ContextView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showContext(int id);
    void showEntry(int id);

private:
    void openCreateTaskDialog();
    void openCreateIdeaDialog();
    void openContextDialog(std::optional<Context> context);
    void openGoalDialog(int contextId, std::optional<Goal> goal);
    void renderNavigation();
    void renderFilters();
    void updateContextCounts();
    void renderTasks();
    const Task &taskById(int id) const;
    const Idea &ideaById(int id) const;
    void showTaskMenu(const QPoint &position);
    void showNavigationContextMenu(int id, const QPoint &globalPosition);

    ApiClient &apiClient;
    SidebarNavigation *navigation;
    QComboBox *statusFilter;
    QComboBox *phaseFilter;
    QLabel *taskCount;
    QListWidget *taskList;
    QHash<int, std::vector<CalendarEntry>> taskPlannings;
    std::vector<Task> tasks;
    std::vector<Idea> ideas;
    std::vector<Routine> routines;
    std::optional<int> entryToShow;
};

#endif // DESKTOP_CONTEXTVIEW_H
