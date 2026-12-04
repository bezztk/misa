#ifndef DESKTOP_TASK_H
#define DESKTOP_TASK_H

#include <QDateTime>
#include <QString>
#include <optional>
#include <vector>

#include "Comment.h"

enum class TaskField {
    Name = 1,
    StateId = 2,
    DueAt = 4
};

enum class TaskRelationType {
    Contains = 1,
    DependsOn = 2,
    ShouldFollow = 3,
    RelatesTo = 4,
    PartOf = 5,
    Blocks = 6,
    ShouldPrecede = 7
};

enum class TaskRelationTarget { Task, Person };

struct TaskRelation {
    int id;
    int targetId;
    QString targetName;
    TaskRelationTarget targetKind;
    TaskRelationType type;
};

struct RoutineTask {
    int executionId;
    int routineId;
    QString systemTypeKey;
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
    qint64 planningCount;
    std::vector<Comment> comments;
    std::vector<TaskRelation> relations;
    std::optional<int> estimatedEffortMinutes;
    std::optional<RoutineTask> routine;

    bool isOpen() const {
        return stateId == 1 || stateId == 2;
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
