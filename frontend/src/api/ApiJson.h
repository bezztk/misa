#ifndef FRONTEND_APIJSON_H
#define FRONTEND_APIJSON_H

#include <QByteArray>
#include <QJsonArray>

namespace ApiJson {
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

#endif // FRONTEND_APIJSON_H
