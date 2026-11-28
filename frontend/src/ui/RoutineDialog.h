#ifndef FRONTEND_ROUTINEDIALOG_H
#define FRONTEND_ROUTINEDIALOG_H

#include "../models/Routine.h"

class QWidget;
class ApiClient;

std::optional<RoutineSettings> showRoutineDialog(
    QWidget *parent, QDate selectedDate, std::optional<SystemRoutineType> systemType = {}
);
void showRoutineEditDialog(QWidget *parent, ApiClient &apiClient, const Routine &routine);

#endif // FRONTEND_ROUTINEDIALOG_H
