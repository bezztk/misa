#ifndef DESKTOP_GOALSELECTION_H
#define DESKTOP_GOALSELECTION_H

#include <QListWidget>

#include <vector>

class ApiClient;
class QComboBox;
class QFormLayout;

class GoalSelection final : public QListWidget {
public:
    GoalSelection(ApiClient &apiClient, QFormLayout &form, QComboBox &context, int entityId);

    [[nodiscard]] std::vector<int> goalIds() const;
    [[nodiscard]] bool hasChanged() const;

private:
    std::vector<int> initialGoalIds;
};

#endif // DESKTOP_GOALSELECTION_H
