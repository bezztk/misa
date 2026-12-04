#ifndef DESKTOP_TASKRELATIONSDIALOG_H
#define DESKTOP_TASKRELATIONSDIALOG_H

class ApiClient;
class QString;
class QWidget;

void showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, int taskId, const QString &taskName
);

#endif // DESKTOP_TASKRELATIONSDIALOG_H
