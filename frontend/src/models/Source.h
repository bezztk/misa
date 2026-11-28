#ifndef FRONTEND_SOURCE_H
#define FRONTEND_SOURCE_H

#include <QByteArray>
#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <QUrl>

struct Source {
    QString id;
    QString title;
    QString url;
    QString filePath;
    QString resourceType;
    QString description;
    int resourceTypeId;
    QByteArray favicon;

    static QString documentFile(const QString &relativePath) {
        const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        return appData.filePath(relativePath);
    }

    QUrl targetUrl() const {
        return filePath.isEmpty() ? QUrl(url) : QUrl::fromLocalFile(documentFile(filePath));
    }
};

#endif // FRONTEND_SOURCE_H
