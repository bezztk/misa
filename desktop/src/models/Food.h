#ifndef DESKTOP_FOOD_H
#define DESKTOP_FOOD_H

#include <QString>

#include <optional>
#include <vector>

struct FoodSummary {
    int id;
    QString name;
    std::optional<double> kilocalories;
    std::optional<double> protein;
    std::optional<double> fat;
    std::optional<double> carbohydrates;
};

struct FoodNutrientGroup {
    QString nameDe;
    QString nameEn;
};

struct FoodComponent {
    QString code;
    QString nameDe;
    QString nameEn;
    QString unit;
    int sortOrder;
    QString formula;
    QString formulaApplication;
    std::optional<double> amountPer100g;
    QString valueMarker;
    QString provenance;
    QString reference;
    std::vector<FoodNutrientGroup> groups;
};

struct FoodDetails {
    QString blsCode;
    QString nameDe;
    QString nameEn;
    QString note;
    std::vector<FoodComponent> components;
};

#endif // DESKTOP_FOOD_H
