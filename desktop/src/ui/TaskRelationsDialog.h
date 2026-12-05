#ifndef DESKTOP_TASKRELATIONSDIALOG_H
#define DESKTOP_TASKRELATIONSDIALOG_H

#include "../models/EntityRelation.h"

class ApiClient;
class QString;
class QWidget;

void showRelationsDialog(
    QWidget *parent, ApiClient &apiClient, RelationSource source, int id, const QString &name
);

#endif // DESKTOP_TASKRELATIONSDIALOG_H
