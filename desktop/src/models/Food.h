#ifndef DESKTOP_FOOD_H
#define DESKTOP_FOOD_H

#include <QString>

#include <optional>

struct FoodSummary {
    QString name;
    std::optional<double> protein;
    std::optional<double> fat;
    std::optional<double> carbohydrates;
};

#endif // DESKTOP_FOOD_H
