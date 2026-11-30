#ifndef DESKTOP_PURSUITUI_H
#define DESKTOP_PURSUITUI_H

#include "../models/DomainNode.h"
#include "../models/Metadata.h"

#include <algorithm>

struct PursuitGoalDisplay {
    QString label;
    QString target;
    QString current;
    bool reached;
};

inline std::vector<PursuitGoalDisplay> pursuitGoalValues(const DomainNode &node, const Metadata &metadata) {
    std::vector<PursuitGoalDisplay> values;
    const auto addGoal = [&values](
        const QString &label, const auto &items, const auto &displayName,
        const std::optional<int> targetId, const std::optional<int> currentId
    ) {
        if (!targetId) {
            return;
        }
        const auto id = [](const auto &item) { return item.id; };
        const auto target = std::ranges::find(items, *targetId, id);
        if (target == items.end()) {
            return;
        }
        const auto current = currentId ? std::ranges::find(items, *currentId, id) : items.end();
        values.push_back({
            label, displayName(*target),
            current == items.end() ? QStringLiteral("Nicht gesetzt") : displayName(*current),
            currentId && *currentId >= *targetId
        });
    };
    const auto metadataName = [](const MetadataItem &item) { return item.displayName.value_or(item.name); };
    addGoal("Kenntnis", metadata.knowledgeLevels,
        [](const KnowledgeLevel &level) { return level.displayName; }, node.pursuit.knowledgeLevelId,
        node.knowledgeLevelId);
    addGoal("Vollständigkeit", metadata.documentCompletenessLevels, metadataName,
        node.pursuit.completenessLevelId, node.completenessLevelId);
    addGoal("Lernkarten", metadata.documentFlashcardStatuses, metadataName,
        node.pursuit.flashcardStatusId, node.flashcardStatusId);
    addGoal("Verifizierung", metadata.documentVerificationStatuses, metadataName,
        node.pursuit.verificationStatusId, node.verificationStatusId);
    addGoal("Prüfniveau", metadata.documentVerificationLevels, metadataName,
        node.pursuit.verificationLevelId, node.verificationLevelId);
    return values;
}

#endif // DESKTOP_PURSUITUI_H
