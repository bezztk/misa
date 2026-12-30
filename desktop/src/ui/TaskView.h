#ifndef DESKTOP_TASKVIEW_H
#define DESKTOP_TASKVIEW_H

#include "ViewTemplate.h"
#include "../models/CalendarEntry.h"
#include "../models/Context.h"
#include "../models/Idea.h"
#include "../models/Routine.h"
#include "../models/Task.h"

#include <QHash>

class ApiClient;
class QComboBox;
class QLabel;
class QListWidget;

class TaskView : public ViewTemplate {
public:
    explicit TaskView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showEntry(int id);

private:
    void openCreateDialog();
    void openCreateIdeaDialog();
    void renderContextFilter();
    void renderFilters();
    void updateContextCounts();
    void renderTasks();
    int selectedContextId() const;
    const Task &taskById(int id) const;
    const Idea &ideaById(int id) const;
    void showTaskMenu(const QPoint &position);

    ApiClient &apiClient;
    QComboBox *contextFilter;
    QComboBox *statusFilter;
    QLabel *taskCount;
    QListWidget *taskList;
    QHash<int, std::vector<CalendarEntry>> taskPlannings;
    std::vector<Context> contexts;
    std::vector<Task> tasks;
    std::vector<Idea> ideas;
    std::vector<Routine> routines;
    std::optional<int> entryToShow;
};

#endif // DESKTOP_TASKVIEW_H
