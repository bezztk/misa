#ifndef DESKTOP_TASKRELATIONSDIALOG_H
#define DESKTOP_TASKRELATIONSDIALOG_H

class ApiClient;
class QString;
class QWidget;
struct Task;
enum class TaskRelationType;

QString taskRelationSentenceTemplate(TaskRelationType type);
QWidget *createTaskRelationRow(ApiClient &apiClient, const Task &task, TaskRelationType type, QWidget *parent);

void showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, int taskId, const QString &taskName
);

#endif // DESKTOP_TASKRELATIONSDIALOG_H
