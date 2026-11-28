#ifndef FRONTEND_ENTITYFIELDVERSION_H
#define FRONTEND_ENTITYFIELDVERSION_H

#include <QDateTime>
#include <QJsonValue>
#include <QString>
#include <optional>

struct EntityFieldVersion {
    int version;
    std::optional<int> versionGroupId;
    QString fieldName;
    QJsonValue oldValue;
    QJsonValue newValue;
    QDateTime changedAt;
};

#endif // FRONTEND_ENTITYFIELDVERSION_H
