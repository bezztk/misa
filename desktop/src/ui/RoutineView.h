#ifndef DESKTOP_ROUTINEVIEW_H
#define DESKTOP_ROUTINEVIEW_H

#include "../models/Routine.h"

#include <QWidget>

class ApiClient;
class QListWidget;
class QShowEvent;

void showRoutineDetail(QWidget *parent, ApiClient &apiClient, Routine routine);
void showRoutinePlanner(QWidget *parent, ApiClient &apiClient, QDate from, QDate through);

class RoutineView final : public QWidget {
public:
    explicit RoutineView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog(const std::optional<SystemRoutineType> &type);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void showRoutineMenu(const QPoint &position);

    ApiClient &apiClient;
    QListWidget *list;
    std::vector<Routine> routines;
};

#endif // DESKTOP_ROUTINEVIEW_H
