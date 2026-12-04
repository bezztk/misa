#ifndef DESKTOP_TASKLINK_H
#define DESKTOP_TASKLINK_H

#include "../models/Task.h"

#include "EntryLink.h"

class ApiClient;

class TaskLink final : public EntryLink {
public:
    TaskLink(ApiClient &apiClient, const Task &task, QWidget *parent,
             Presentation presentation = Presentation::Compact);

    static void openTask(QWidget *source, ApiClient &apiClient, int id);
    static void showMenu(QWidget *parent, ApiClient &apiClient, Task task, const QPoint &position);
    static void showComments(QWidget *parent, ApiClient &apiClient, Task task);
};

#endif // DESKTOP_TASKLINK_H
