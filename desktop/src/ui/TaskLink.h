#ifndef DESKTOP_TASKLINK_H
#define DESKTOP_TASKLINK_H

#include "../models/Task.h"

#include "EntryLink.h"

class ApiClient;

class TaskLink final : public EntryLink {
public:
    TaskLink(ApiClient &apiClient, const Task &task, QWidget *parent,
             Presentation presentation = Presentation::Compact);
    TaskLink(ApiClient &apiClient, int id, const QString &name, QWidget *parent);

    static void openTask(QWidget *source, ApiClient &apiClient, int id);
    static void showMenu(QWidget *parent, ApiClient &apiClient, Task task, const QPoint &position);
    static void showComments(QWidget *parent, ApiClient &apiClient, Task task);

private:
    TaskLink(ApiClient &apiClient, int id, const QString &name, QWidget *parent, Presentation presentation);
};

#endif // DESKTOP_TASKLINK_H
