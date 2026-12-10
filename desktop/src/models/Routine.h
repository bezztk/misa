#ifndef DESKTOP_ROUTINE_H
#define DESKTOP_ROUTINE_H

#include "Comment.h"

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

struct RoutineSettings {
    QString name;
    QString systemRoutineTypeKey;
    int workoutPlanId = 0;
    bool isActive = true;
    QString recurrenceRule;
    QDateTime startAt;
    std::optional<QDate> endOn;
    std::optional<int> maxOccurrences;
    std::optional<int> estimatedDurationMinutes;
    QString flexiblePeriod;
    int occurrencesPerPeriod = 0;
    QString expirationPolicy = "Never";
};

struct Routine {
    int id;
    int entityId;
    RoutineSettings settings;
    QDateTime nextScheduledAt;
    qint64 pastExecutionCount;
    std::vector<Comment> comments;
};

struct SystemRoutineType {
    QString key;
    QString name;
    bool isCreated;
};

#endif // DESKTOP_ROUTINE_H
