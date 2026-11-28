#ifndef FRONTEND_ROUTINE_H
#define FRONTEND_ROUTINE_H

#include "Comment.h"

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

enum class RoutineField {
    Name = 1,
    RecurrenceRule = 2,
    StartAt = 3,
    EndOn = 4,
    MaxOccurrences = 5,
    EstimatedDurationMinutes = 6
};

struct RoutineSettings {
    QString name;
    QString systemRoutineTypeKey;
    QString recurrenceRule;
    QDateTime startAt;
    std::optional<QDate> endOn;
    std::optional<int> maxOccurrences;
    std::optional<int> estimatedDurationMinutes;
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

#endif // FRONTEND_ROUTINE_H
