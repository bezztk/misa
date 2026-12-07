#ifndef DESKTOP_APIJSON_H
#define DESKTOP_APIJSON_H

#include "../models/IconAppearance.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>

#include <vector>

namespace ApiJson {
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
    QPixmap png;
    const QByteArray data = toBytes(object["icon"]);
    if (!data.isEmpty()) png.loadFromData(data, "PNG");
    return {object["icon_id"].toInt(), QColor(object["icon_color"].toString()), QIcon(png)};
}

inline QJsonObject fromIconAppearance(const IconAppearance &appearance) {
    return {
        {"icon_id", appearance.id ? QJsonValue(appearance.id) : QJsonValue(QJsonValue::Null)},
        {"icon_color", appearance.color.isValid() ? QJsonValue(appearance.color.name()) : QJsonValue(QJsonValue::Null)}
    };
}
}

#endif // DESKTOP_APIJSON_H
