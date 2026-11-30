#ifndef DESKTOP_CONTEXT_H
#define DESKTOP_CONTEXT_H

#include "Goal.h"

#include <QByteArray>
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

struct Context {
    int id;
    QString title;
    QByteArray icon;
    QColor color;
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

inline QColor contextTint(QColor color) {
    color.setAlpha(36);
    return color;
}

#endif // DESKTOP_CONTEXT_H
