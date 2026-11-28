#ifndef FRONTEND_ROUTINEDIALOG_H
#define FRONTEND_ROUTINEDIALOG_H

#include "../models/Routine.h"

class QWidget;
class ApiClient;

std::optional<RoutineSettings> showRoutineDialog(
    QWidget *parent, QDate selectedDate, std::optional<SystemRoutineType> systemType = {}
);
void showRoutineManagementDialog(QWidget *parent, ApiClient &apiClient);

#endif // FRONTEND_ROUTINEDIALOG_H
