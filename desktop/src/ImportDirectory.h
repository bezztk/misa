#ifndef DESKTOP_IMPORT_DIRECTORY_H
#define DESKTOP_IMPORT_DIRECTORY_H

#include <QDateTime>
#include <QDir>

#include <optional>

inline std::optional<qint64> createImportDirectory(const QDir &parent) {
    if (!QDir().mkpath(parent.absolutePath())) {
        return std::nullopt;
    }

    for (qint64 id = QDateTime::currentMSecsSinceEpoch();; ++id) {
        const QString name = QString::number(id);
        if (parent.mkdir(name)) {
            return id;
        }
        if (!parent.exists(name)) {
            return std::nullopt;
        }
    }
}

#endif // DESKTOP_IMPORT_DIRECTORY_H
