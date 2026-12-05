#ifndef DESKTOP_ROUTINEVIEW_H
#define DESKTOP_ROUTINEVIEW_H

class ApiClient;
class QPoint;
class QWidget;
struct Routine;

void showRoutineManagementDialog(QWidget *parent, ApiClient &apiClient);
void showRoutineMenu(QWidget *parent, ApiClient &apiClient, Routine routine, const QPoint &position);

#endif // DESKTOP_ROUTINEVIEW_H
