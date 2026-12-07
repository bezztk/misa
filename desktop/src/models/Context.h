#ifndef DESKTOP_CONTEXT_H
#define DESKTOP_CONTEXT_H

#include "Goal.h"

#include <QByteArray>
#include <QIcon>
#include <QPixmap>
#include <QString>

struct Context {
    int id;
    QString title;
    int iconId;
    QByteArray icon;
    qint64 entityCount;
    std::vector<Goal> goals;
};

inline QIcon contextIcon(const QByteArray &png) {
    QPixmap pixmap;
    if (!png.isEmpty()) {
        pixmap.loadFromData(png, "PNG");
    }
    return QIcon(pixmap);
}

#endif // DESKTOP_CONTEXT_H
