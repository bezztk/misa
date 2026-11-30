#ifndef DESKTOP_TASKEDITDIALOG_H
#define DESKTOP_TASKEDITDIALOG_H

#include "../models/Task.h"

class ApiClient;
class QWidget;

void showTaskCreateDialog(
    QWidget *parent,
    ApiClient &apiClient,
    int selectedContextId,
    std::optional<int> domainNodeId = std::nullopt
);

void showTaskEditDialog(
    QWidget *parent,
    ApiClient &apiClient,
    Task task
);

#endif // DESKTOP_TASKEDITDIALOG_H
