#pragma once

#include <QIcon>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

class ApiClient;
class QPoint;
class QWidget;

class EntityContextMenu final {
public:
    struct Action {
        QIcon icon;
        QString label;
        std::function<void()> run;
        bool enabled = true;
        std::vector<Action> children;
        std::optional<bool> checked;
    };

    struct Actions {
        std::function<void()> edit;
        std::function<void()> remove;
        std::vector<Action> extra;
        bool showFavorite = true;
    };

    static void popup(QWidget &owner, ApiClient &apiClient, int entityTypeId, int entityId,
                      const QPoint &position, Actions actions);
};
