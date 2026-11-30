#ifndef DESKTOP_TASKPRIORITY_H
#define DESKTOP_TASKPRIORITY_H

#include "../models/Metadata.h"

#include <algorithm>

inline const MetadataItem *importantTaskPriority(const Metadata &metadata, const int id) {
    const auto &priorities = metadata.systemTaskPriorities;
    const auto priority = std::ranges::find(priorities, id, &MetadataItem::id);
    if (priority != priorities.end() && (priority->name == "high" || priority->name == "critical")) {
        return &*priority;
    }
    return nullptr;
}

#endif // DESKTOP_TASKPRIORITY_H
