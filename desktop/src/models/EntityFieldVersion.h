#ifndef DESKTOP_ENTITYFIELDVERSION_H
#define DESKTOP_ENTITYFIELDVERSION_H

#include <QDateTime>
#include <QJsonValue>
#include <QString>

struct EntityFieldVersion {
    int version;
    QString fieldName;
    QJsonValue oldValue;
    QJsonValue newValue;
    QDateTime changedAt;
};

#endif // DESKTOP_ENTITYFIELDVERSION_H
