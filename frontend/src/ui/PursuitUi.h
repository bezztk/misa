#ifndef FRONTEND_PURSUITUI_H
#define FRONTEND_PURSUITUI_H

#include "../models/DomainNode.h"
#include "../models/Metadata.h"

#include <algorithm>

struct PursuitGoalDisplay {
    QString label;
    QString value;
};

inline std::vector<PursuitGoalDisplay> pursuitGoalValues(const PursuitGoals &goals, const Metadata &metadata) {
    std::vector<PursuitGoalDisplay> values;
    if (goals.knowledgeLevelId) {
        const auto level = std::ranges::find(
            metadata.knowledgeLevels, *goals.knowledgeLevelId, &KnowledgeLevel::id
        );
        if (level != metadata.knowledgeLevels.end()) {
            values.push_back({"Kenntnisstufe", level->displayName});
        }
    }

    const auto addGoal = [&values](
        const QString &label, const std::vector<MetadataItem> &items, const std::optional<int> id
    ) {
        if (id) {
            const auto item = std::ranges::find(items, *id, &MetadataItem::id);
            if (item != items.end()) {
                values.push_back({label, item->displayName.value_or(item->name)});
            }
        }
    };
    addGoal("Vollständigkeit", metadata.documentCompletenessLevels, goals.completenessLevelId);
    addGoal("Lernkartenstatus", metadata.documentFlashcardStatuses, goals.flashcardStatusId);
    addGoal("Verifizierungsstatus", metadata.documentVerificationStatuses, goals.verificationStatusId);
    addGoal("Verifizierungsniveau", metadata.documentVerificationLevels, goals.verificationLevelId);
    return values;
}

#endif // FRONTEND_PURSUITUI_H
