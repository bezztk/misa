#ifndef DESKTOP_APIJSON_H
#define DESKTOP_APIJSON_H

#include "../models/IconAppearance.h"
#include "../models/Tag.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>

#include <vector>

namespace ApiJson {
inline TagAppearance toTagAppearance(const QJsonObject &object) {
    QPixmap icon;
    const QByteArray data = QByteArray::fromBase64(object["icon"].toString().toLatin1());
    if (!data.isEmpty()) icon.loadFromData(data, "WEBP");
    return {QColor(object["color"].toString()), object["icon_id"].toInt(), QIcon(icon)};
}

inline AssignedTags toAssignedTags(const QJsonValue &value) {
    const auto items = value.toArray();
    AssignedTags tags;
    tags.reserve(items.size());
    for (const auto &item : items) {
        const auto tag = item.toObject();
        tags.append(AssignedTag{
            tag["id"].toInt(), tag["name"].toString(), toTagAppearance(tag),
            tag["system_key"].toString(), tag["is_rating"].toBool()
        });
    }
    return tags;
}

inline QJsonArray fromIds(const std::vector<int> &ids) {
    QJsonArray array;
    for (const int id : ids) {
        array.append(id);
    }
    return array;
}

inline QByteArray toBytes(const QJsonValue &value) {
    const auto array = value.toArray();
    QByteArray bytes;
    bytes.reserve(array.size());
    for (const QJsonValue &byte : array) {
        bytes.append(static_cast<char>(byte.toInt()));
    }
    return bytes;
}

inline IconAppearance toIconAppearance(const QJsonObject &object) {
    QPixmap icon;
    const QByteArray data = toBytes(object["icon"]);
    if (!data.isEmpty()) icon.loadFromData(data, "WEBP");
    return {object["icon_id"].toInt(), QColor(object["icon_color"].toString()), QIcon(icon)};
}

inline QJsonObject fromIconAppearance(const IconAppearance &appearance) {
    return {
        {"icon_id", appearance.id ? QJsonValue(appearance.id) : QJsonValue(QJsonValue::Null)},
        {"icon_color", appearance.color.isValid() ? QJsonValue(appearance.color.name()) : QJsonValue(QJsonValue::Null)}
    };
}
}

#endif // DESKTOP_APIJSON_H
