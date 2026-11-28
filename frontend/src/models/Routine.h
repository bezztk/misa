#ifndef FRONTEND_ROUTINE_H
#define FRONTEND_ROUTINE_H

#include <QDateTime>
#include <QString>

#include <optional>

struct CreateRoutine {
    QString name;
    QString recurrenceRule;
    QDateTime startAt;
    std::optional<QDate> endOn;
    std::optional<int> maxOccurrences;
    int estimatedDurationMinutes;
};

#endif // FRONTEND_ROUTINE_H
