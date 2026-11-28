#ifndef FRONTEND_ROUTINEVIEW_H
#define FRONTEND_ROUTINEVIEW_H

#include "../models/Routine.h"

#include <QWidget>

class ApiClient;
class QListWidget;

class RoutineView final : public QWidget {
public:
    explicit RoutineView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog(const std::optional<SystemRoutineType> &type);

private:
    void showRoutineMenu(const QPoint &position);

    ApiClient &apiClient;
    QListWidget *list;
    std::vector<Routine> routines;
};

#endif // FRONTEND_ROUTINEVIEW_H
