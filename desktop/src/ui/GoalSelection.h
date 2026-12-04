#ifndef DESKTOP_GOALSELECTION_H
#define DESKTOP_GOALSELECTION_H

#include <QComboBox>

#include <optional>

class ApiClient;
class QFormLayout;

class GoalSelection final : public QComboBox {
public:
    GoalSelection(ApiClient &apiClient, QFormLayout &form, QComboBox &context, int entityId);

    [[nodiscard]] std::optional<int> goalId() const;
    [[nodiscard]] bool hasChanged() const;

private:
    std::optional<int> initialGoalId;
};

#endif // DESKTOP_GOALSELECTION_H
