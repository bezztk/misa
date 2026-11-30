#ifndef DESKTOP_PURSUITUI_H
#define DESKTOP_PURSUITUI_H

#include "../models/DomainNode.h"
#include "../models/Metadata.h"
#include "resources/Icons.h"

#include <algorithm>

struct PursuitGoalDisplay {
    QString label;
    QIcon icon;
    QString target;
    QString current;
    bool reached;
};

inline std::vector<PursuitGoalDisplay> pursuitGoalValues(const DomainNode &node, const Metadata &metadata) {
    std::vector<PursuitGoalDisplay> values;
    const auto addGoal = [&values](
        const QString &label, const QIcon &icon, const auto &items, const auto &displayName,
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
            label, icon, displayName(*target),
            current == items.end() ? QStringLiteral("Nicht gesetzt") : displayName(*current),
            currentId && *currentId >= *targetId
        });
    };
    const auto metadataName = [](const MetadataItem &item) { return item.displayName.value_or(item.name); };
    static const QIcon knowledgeIcon = Icons::get(Icons::Brain);
    static const QIcon completenessIcon = Icons::get(Icons::DocumentCompleteness);
    static const QIcon flashcardIcon = Icons::get(Icons::Layers);
    static const QIcon verificationStatusIcon = Icons::get(Icons::DocumentVerificationCompleteness);
    static const QIcon verificationLevelIcon = Icons::get(Icons::DocumentVerificationGrade);
    addGoal("Kenntnisstufe", knowledgeIcon, metadata.knowledgeLevels,
        [](const KnowledgeLevel &level) { return level.displayName; }, node.pursuit.knowledgeLevelId,
        node.knowledgeLevelId);
    addGoal("Vollständigkeit", completenessIcon, metadata.documentCompletenessLevels, metadataName,
        node.pursuit.completenessLevelId, node.completenessLevelId);
    addGoal("Lernkartenstatus", flashcardIcon, metadata.documentFlashcardStatuses, metadataName,
        node.pursuit.flashcardStatusId, node.flashcardStatusId);
    addGoal("Verifizierungsstatus", verificationStatusIcon, metadata.documentVerificationStatuses, metadataName,
        node.pursuit.verificationStatusId, node.verificationStatusId);
    addGoal("Verifizierungsniveau", verificationLevelIcon, metadata.documentVerificationLevels, metadataName,
        node.pursuit.verificationLevelId, node.verificationLevelId);
    return values;
}

#endif // DESKTOP_PURSUITUI_H
