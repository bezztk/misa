#ifndef DESKTOP_ROUTINEDIALOG_H
#define DESKTOP_ROUTINEDIALOG_H

#include "../models/Routine.h"

class QWidget;
class ApiClient;

std::optional<RoutineSettings> showRoutineDialog(
    QWidget *parent, ApiClient &apiClient, QDate selectedDate, std::optional<SystemRoutineType> systemType = {}
);
void showRoutineEditDialog(QWidget *parent, ApiClient &apiClient, const Routine &routine);

#endif // DESKTOP_ROUTINEDIALOG_H
