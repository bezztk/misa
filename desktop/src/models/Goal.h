#ifndef DESKTOP_GOAL_H
#define DESKTOP_GOAL_H

#include <QDateTime>
#include <QString>

#include <vector>

struct Goal {
    int entityId;
    int contextId;
    QString name;
    QString description;
    QDate deadline;
    QDateTime completedAt;
    std::vector<int> entityIds;
};

#endif // DESKTOP_GOAL_H
