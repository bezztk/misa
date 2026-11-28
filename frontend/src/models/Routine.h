#ifndef FRONTEND_ROUTINE_H
#define FRONTEND_ROUTINE_H

#include <QDateTime>
#include <QString>

#include <optional>

struct RoutineSettings {
    QString name;
    QString systemRoutineTypeKey;
    QString recurrenceRule;
    QDateTime startAt;
    std::optional<QDate> endOn;
    std::optional<int> maxOccurrences;
    int estimatedDurationMinutes;
};

struct Routine {
    int id;
    int entityId;
    RoutineSettings settings;
};

struct SystemRoutineType {
    QString key;
    QString name;
    bool isCreated;
};

#endif // FRONTEND_ROUTINE_H
