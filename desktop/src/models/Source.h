#ifndef DESKTOP_SOURCE_H
#define DESKTOP_SOURCE_H

#include <QByteArray>
#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QUrl>

struct Source {
    int id = 0;
    int entityId = 0;
    QString title;
    QString url;
    QString filePath;
    QStringList tags;
    QByteArray favicon;

    static QString documentFile(const QString &relativePath) {
        const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        return appData.filePath(relativePath);
    }

    QUrl targetUrl() const {
        return filePath.isEmpty() ? QUrl(url) : QUrl::fromLocalFile(documentFile(filePath));
    }
};

#endif // DESKTOP_SOURCE_H
