#include "GoalSelection.h"

#include "../api/ApiClient.h"

#include <QFormLayout>

#include <algorithm>

GoalSelection::GoalSelection(ApiClient &apiClient, QFormLayout &form, QComboBox &context, const int entityId)
    : QComboBox(context.parentWidget()) {
    form.addRow("Ziel", this);
    const int initialContextId = context.currentData().toInt();
    const auto populate = [this, &apiClient, &form, &context, initialContextId, entityId] {
        const int contextId = context.currentData().toInt();
        const auto &contexts = apiClient.contexts();
        const auto selected = std::ranges::find(contexts, contextId, &Context::id);
        clear();
        addItem("Kein Ziel");
        if (selected != contexts.end()) {
            for (const Goal &goal : selected->goals) {
                addItem(goal.completedAt.isValid() ? goal.name + " (abgeschlossen)" : goal.name, goal.entityId);
                if (contextId == initialContextId && std::ranges::contains(goal.entityIds, entityId)) {
                    setCurrentIndex(count() - 1);
                }
            }
        }
        form.setRowVisible(this, contextId != 0);
        setEnabled(count() > 1);
    };
    populate();
    initialGoalId = goalId();
    connect(&context, &QComboBox::currentIndexChanged, this, populate);
}

std::optional<int> GoalSelection::goalId() const {
    const auto value = currentData();
    return value.isValid() ? std::optional(value.toInt()) : std::nullopt;
}

bool GoalSelection::hasChanged() const {
    return goalId() != initialGoalId;
}
