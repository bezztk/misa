#ifndef FRONTEND_ROUTINEDIALOG_H
#define FRONTEND_ROUTINEDIALOG_H

#include "../models/Routine.h"

class QWidget;

std::optional<CreateRoutine> showRoutineDialog(QWidget *parent, QDate selectedDate);

#endif // FRONTEND_ROUTINEDIALOG_H
