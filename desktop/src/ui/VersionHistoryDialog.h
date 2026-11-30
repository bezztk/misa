#ifndef DESKTOP_VERSIONHISTORYDIALOG_H
#define DESKTOP_VERSIONHISTORYDIALOG_H

#include <QString>

class ApiClient;
class QWidget;

void showVersionHistoryDialog(
    QWidget *parent,
    ApiClient &apiClient,
    int entityId,
    const QString &title,
    bool idea = false
);

void showDocumentVersionHistoryDialog(
    QWidget *parent,
    ApiClient &apiClient,
    int nodeId,
    const QString &title
);

#endif // DESKTOP_VERSIONHISTORYDIALOG_H
