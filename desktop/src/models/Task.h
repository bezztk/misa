#ifndef DESKTOP_TASK_H
#define DESKTOP_TASK_H

#include <QDateTime>
#include <QString>
#include <optional>
#include <vector>

#include "Comment.h"
#include "EntityRelation.h"
#include "Tag.h"

enum class TaskField {
    Name = 1,
    StateId = 2,
    DueAt = 4
};

struct RoutineTask {
    int executionId;
    int routineId;
    QString systemTypeKey;
    int workoutPlanId;
    QDateTime windowStart;
    QDateTime windowEnd;
    QDateTime scheduledAt;
    bool canUnschedule;

    bool isCurrent(const QDateTime &now) const {
        return windowStart <= now && now < windowEnd;
    }
};

struct Task {
    int id;
    std::vector<int> contextIds;
    std::optional<int> domainNodeId;
    QString domainNodeName;
    QString name;
    int stateId;
    std::optional<int> importanceId;
    std::optional<int> urgencyId;
    QDateTime dueAt;
    std::vector<Comment> comments;
    std::vector<EntityRelation> relations;
    std::optional<int> estimatedEffortMinutes;
    std::optional<RoutineTask> routine;
    AssignedTags tags;

    static bool isOpenState(const int state) {
        return state == 1 || state == 2;
    }

    bool isOpen() const {
        return isOpenState(stateId);
    }
};

struct CreateTask {
    QString name;
    std::vector<int> contextIds;
    std::optional<int> importanceId;
    std::optional<int> urgencyId;
    std::optional<int> domainNodeId;
    QDateTime dueAt;
};

#endif //DESKTOP_TASK_H
