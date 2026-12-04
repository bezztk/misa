#ifndef DESKTOP_TASKLINK_H
#define DESKTOP_TASKLINK_H

#include "../models/Task.h"

#include <QPushButton>

class ApiClient;

class TaskLink final : public QPushButton {
public:
    TaskLink(ApiClient &apiClient, const Task &task, QWidget *parent);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    static void openTask(QWidget *source, ApiClient &apiClient, int id);
    static void showMenu(QWidget *parent, ApiClient &apiClient, Task task, const QPoint &position);
    static void showComments(QWidget *parent, ApiClient &apiClient, Task task);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    ApiClient &apiClient;
    const Task task;
};

#endif // DESKTOP_TASKLINK_H
