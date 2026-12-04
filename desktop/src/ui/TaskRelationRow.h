#ifndef DESKTOP_TASKRELATIONROW_H
#define DESKTOP_TASKRELATIONROW_H

class ApiClient;
class QWidget;
struct Task;
enum class TaskRelationType;

enum class TaskRelationRowSize { Compact, Expanded };

QWidget *createTaskRelationRow(ApiClient &apiClient, const Task &task, TaskRelationType type,
                               TaskRelationRowSize size, QWidget *parent);

#endif // DESKTOP_TASKRELATIONROW_H
