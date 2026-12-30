#ifndef DESKTOP_NUTRITIONVIEW_H
#define DESKTOP_NUTRITIONVIEW_H

#include "ViewTemplate.h"

class ApiClient;
class QListWidget;
class QScrollArea;
class QStackedWidget;
struct FoodDetails;
struct RecipeDetails;

class NutritionView final : public ViewTemplate {
public:
    explicit NutritionView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    struct Catalog {
        QListWidget *list;
        QString query;
    };

    void createRecipe();
    Catalog createCatalog(QWidget &page, const QString &name);
    void setFoodStatus(const QString &text);
    void switchCatalog();
    void loadFoods();
    void loadRecipes();
    void selectFood(int foodId);
    void selectRecipe(int recipeId);
    void showRecipeMenu(const QPoint &position);
    void editRecipe(int id);
    void showRecipeEditor(RecipeDetails recipe);
    void deleteRecipe(int id, const QString &name);
    void openDetail(QWidget *content);
    void clearDetail();
    void showFoodDetails(const FoodDetails &food);
    void showRecipeDetails(const RecipeDetails &recipe);

    ApiClient &apiClient;
    Catalog foods;
    Catalog recipes;
    QString foodStatus;
    QStackedWidget *pages;
    QWidget *recipePage;
    QScrollArea *detail;
    int selectedFoodId = 0;
    int selectedRecipeId = 0;
    quint64 foodListRequestId = 0;
    quint64 recipeListRequestId = 0;
    quint64 detailRequestId = 0;
    bool recipeActionPending = false;
};

#endif // DESKTOP_NUTRITIONVIEW_H
