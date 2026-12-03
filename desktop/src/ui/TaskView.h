#ifndef DESKTOP_TASKVIEW_H
#define DESKTOP_TASKVIEW_H

#include "../models/Context.h"
#include "../models/Routine.h"
#include "../models/Task.h"

#include <QWidget>
#include <functional>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;

void showTaskActions(QWidget *parent, ApiClient &apiClient, const Task &task, const QPoint &position,
                     const std::function<void(int)> &openTask);

class TaskView : public QWidget {
public:
    explicit TaskView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();
    void showTask(int id);

private:
    void renderContextFilter();
    void renderFilters();
    void updateContextCounts();
    void renderTasks();
    int selectedContextId() const;
    const Task &taskById(int id) const;
    void showTaskComments(const Task &task);
    void showTaskMenu(const QPoint &position);

    ApiClient &apiClient;
    QComboBox *contextFilter;
    QLineEdit *search;
    QComboBox *statusFilter;
    QComboBox *priorityFilter;
    QLabel *taskCount;
    QListWidget *taskList;
    std::vector<Context> contexts;
    std::vector<Task> tasks;
    std::vector<Routine> routines;
    std::optional<int> taskToShow;
};

#endif // DESKTOP_TASKVIEW_H
