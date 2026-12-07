#ifndef DESKTOP_SOURCE_H
#define DESKTOP_SOURCE_H

#include <QByteArray>
#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#include <optional>

struct Source {
    int id = 0;
    QString title;
    QString url;
    QString filePath;
    std::optional<int> categoryId;
    QByteArray favicon;

    static QString documentFile(const QString &relativePath) {
        const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        return appData.filePath(relativePath);
    }

    QUrl targetUrl() const {
        return filePath.isEmpty() ? QUrl(url) : QUrl::fromLocalFile(documentFile(filePath));
    }
};

struct SourceCategory {
    int id;
    QString name;
};

#endif // DESKTOP_SOURCE_H
