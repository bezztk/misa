#pragma once

#include <QColor>
#include <QIcon>

struct IconAppearance {
    int id = 0;
    QColor color;
    QIcon original;

    QIcon rendered() const;
};
