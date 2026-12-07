#ifndef DESKTOP_CONTEXT_H
#define DESKTOP_CONTEXT_H

#include "Goal.h"
#include "IconAppearance.h"

#include <QString>

struct Context {
    int id;
    QString title;
    IconAppearance icon;
    qint64 entityCount;
    std::vector<Goal> goals;
};

#endif // DESKTOP_CONTEXT_H
