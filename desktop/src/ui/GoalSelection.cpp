#include "GoalSelection.h"

#include "../api/ApiClient.h"

#include <QComboBox>
#include <QFormLayout>

#include <algorithm>

GoalSelection::GoalSelection(ApiClient &apiClient, QFormLayout &form, QComboBox &context, const int entityId)
    : QListWidget(context.parentWidget()) {
    setMaximumHeight(120);
    form.addRow("Ziele", this);
    const int initialContextId = context.currentData().toInt();
    const auto populate = [this, &apiClient, &form, &context, initialContextId, entityId] {
        const int contextId = context.currentData().toInt();
        const auto &contexts = apiClient.contexts();
        const auto selected = std::ranges::find(contexts, contextId, &Context::id);
        clear();
        if (selected != contexts.end()) {
            for (const Goal &goal : selected->goals) {
                auto *item = new QListWidgetItem(
                    goal.completedAt.isValid() ? goal.name + " (abgeschlossen)" : goal.name, this);
                item->setData(Qt::UserRole, goal.entityId);
                const bool assigned = contextId == initialContextId && std::ranges::contains(goal.entityIds, entityId);
                item->setCheckState(assigned ? Qt::Checked : Qt::Unchecked);
            }
        }
        form.setRowVisible(this, count() > 0);
    };
    populate();
    initialGoalIds = goalIds();
    connect(&context, &QComboBox::currentIndexChanged, this, populate);
}

std::vector<int> GoalSelection::goalIds() const {
    std::vector<int> goals;
    for (int row = 0; row < count(); ++row) {
        const auto *goal = item(row);
        if (goal->checkState() == Qt::Checked) {
            goals.push_back(goal->data(Qt::UserRole).toInt());
        }
    }
    return goals;
}

bool GoalSelection::hasChanged() const {
    return goalIds() != initialGoalIds;
}
