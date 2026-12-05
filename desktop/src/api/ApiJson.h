#ifndef DESKTOP_APIJSON_H
#define DESKTOP_APIJSON_H

#include <QByteArray>
#include <QJsonArray>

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

inline QJsonArray fromBytes(const QByteArray &bytes) {
    QJsonArray array;
    for (const unsigned char byte : bytes) {
        array.append(byte);
    }
    return array;
}
}

#endif // DESKTOP_APIJSON_H
