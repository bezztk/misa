#pragma once

#include <QDateTime>
#include <QString>

struct FileLocation {
    QString root;
    QString path;

    bool operator==(const FileLocation &) const = default;
};

struct FileRoot {
    QString id;
    QString name;
    bool writable;
};

struct FileEntry {
    QString name;
    bool directory;
    qint64 size;
    QDateTime modifiedAt;
};
