#ifndef DESKTOP_IDEA_H
#define DESKTOP_IDEA_H

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

#include "Comment.h"
#include "Tag.h"

enum class IdeaField {
    Title = 1,
    Content = 2,
    PhaseId = 3,
    StateId = 4
};

struct Idea {
    int id;
    QString title;
    QString content;
    int phaseId;
    int stateId;
    std::optional<int> contextId;
    QDateTime createdAt;
    std::optional<QDateTime> completedAt;
    std::vector<Comment> comments;
    AssignedTags tags;
};

struct CreateIdea {
    QString title;
    QString content;
};

#endif // DESKTOP_IDEA_H
