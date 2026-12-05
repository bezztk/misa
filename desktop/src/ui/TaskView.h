#ifndef DESKTOP_TASKVIEW_H
#define DESKTOP_TASKVIEW_H

#include "../models/CalendarEntry.h"
#include "../models/Context.h"
#include "../models/Routine.h"
#include "../models/Task.h"

#include <QHash>
#include <QWidget>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTimer;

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
    void refreshCardTimes();
    int selectedContextId() const;
    const Task &taskById(int id) const;
    void showTaskMenu(const QPoint &position);

    ApiClient &apiClient;
    QComboBox *contextFilter;
    QLineEdit *search;
    QComboBox *statusFilter;
    QLabel *taskCount;
    QListWidget *taskList;
    QTimer *cardClock;
    QHash<int, std::vector<CalendarEntry>> taskPlannings;
    std::vector<Context> contexts;
    std::vector<Task> tasks;
    std::vector<Routine> routines;
    std::optional<int> taskToShow;
};

#endif // DESKTOP_TASKVIEW_H
