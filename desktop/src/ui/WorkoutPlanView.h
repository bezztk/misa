#pragma once

#include "../models/Fitness.h"

#include <QWidget>

class ApiClient;
class QLabel;
class QListWidget;

class WorkoutPlanView final : public QWidget {
    Q_OBJECT

public:
    explicit WorkoutPlanView(ApiClient &apiClient, QWidget *parent = nullptr);
    void selectPlan(int planId);

signals:
    void exerciseRequested(int exerciseId, const QString &name);

private:
    int selectedPlanId() const;
    void reloadPlans();
    void loadExercises();
    void addExerciseRow(const WorkoutPlanExercise &exercise);
    void showPlanMenu(const QPoint &position);
    void showExerciseMenu(const QPoint &position);

    ApiClient &apiClient;
    QListWidget *plans;
    QListWidget *exerciseList;
    QLabel *status;
    std::vector<WorkoutPlan> planEntries;
    std::vector<WorkoutPlanExercise> exercises;
    int requestedPlanId = 0;
    quint64 planRequest = 0;
    quint64 exerciseRequest = 0;
};
