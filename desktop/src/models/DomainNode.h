#ifndef DESKTOP_DOMAINNODE_H
#define DESKTOP_DOMAINNODE_H

#include <QString>

#include <optional>
#include <vector>

#include "Comment.h"

enum class DomainNodeField {
    Name = 1,
    KnowledgeLevelId = 2,
    CompletenessLevelId = 3,
    VerificationStatusId = 5,
    VerificationLevelId = 6
};

struct PursuitGoals {
    std::optional<int> knowledgeLevelId;
    std::optional<int> completenessLevelId;
    std::optional<int> verificationStatusId;
    std::optional<int> verificationLevelId;

    bool operator==(const PursuitGoals &) const = default;
};

struct DomainNode {
    int id;
    std::optional<int> domainId{};
    std::optional<int> parentId{};
    std::optional<int> contextId{};
    std::optional<int> knowledgeLevelId{};
    QString name;
    bool hasDocument;
    int taskCount;
    std::optional<int> completenessLevelId{};
    std::optional<int> verificationStatusId{};
    std::optional<int> verificationLevelId{};
    PursuitGoals pursuit{};
    std::vector<Comment> comments;
};

#endif // DESKTOP_DOMAINNODE_H
