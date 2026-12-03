#ifndef DESKTOP_TASKRELATIONSDIALOG_H
#define DESKTOP_TASKRELATIONSDIALOG_H

#include <optional>

class ApiClient;
class QString;
class QWidget;
enum class TaskRelationType;

QString taskRelationSentenceTemplate(TaskRelationType type);

std::optional<int> showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, int taskId, const QString &taskName
);

#endif // DESKTOP_TASKRELATIONSDIALOG_H
