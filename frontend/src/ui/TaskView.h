#ifndef FRONTEND_TASKVIEW_H
#define FRONTEND_TASKVIEW_H

#include "../models/Context.h"
#include "../models/Task.h"

#include <QWidget>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;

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
    void openScheduleDialog(const Task &task, bool isReminder);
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
    std::optional<int> taskToShow;
};

#endif // FRONTEND_TASKVIEW_H
