#ifndef DESKTOP_RECIPE_H
#define DESKTOP_RECIPE_H

#include "Food.h"

struct RecipeSummary {
    int id = 0;
    QString name;
    int mediaAssetId = 0;
    int servings = 1;
    std::optional<double> kilocalories;
    std::optional<double> protein;
    std::optional<double> fat;
    std::optional<double> carbohydrates;
};

struct RecipeIngredient {
    int blsFoodId;
    QString name;
    double weightGrams;
};

struct RecipeNutrient {
    QString code;
    QString nameDe;
    QString unit;
    std::optional<double> amountPerServing;
    std::optional<double> amountTotal;
    std::vector<FoodNutrientGroup> groups;
};

struct RecipeDetails {
    RecipeSummary recipe;
    double totalWeightGrams = 0;
    std::vector<RecipeIngredient> ingredients;
    std::vector<RecipeNutrient> components;
};

#endif // DESKTOP_RECIPE_H
