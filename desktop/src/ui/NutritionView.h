#ifndef DESKTOP_NUTRITIONVIEW_H
#define DESKTOP_NUTRITIONVIEW_H

#include <QWidget>

class ApiClient;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QTabBar;
class WorkspaceSplitter;
struct FoodDetails;
struct RecipeDetails;
struct RecipeSummary;

class NutritionView final : public QWidget {
public:
    explicit NutritionView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    struct Catalog {
        QLineEdit *search;
        QListWidget *list;
        QLabel *count;
    };

    Catalog createCatalog(QWidget &page, const QString &searchLabel, bool recipes = false);
    void switchCatalog();
    void loadFoods();
    void loadRecipes();
    void selectFood(int foodId);
    void selectRecipe(int recipeId);
    void editRecipe(const RecipeDetails &recipe);
    void deleteRecipe(const RecipeSummary &recipe, QWidget &button);
    void openDetail(QWidget *content);
    void clearDetail();
    void showFoodDetails(const FoodDetails &food);
    void showRecipeDetails(const RecipeDetails &recipe);

    ApiClient &apiClient;
    Catalog foods;
    Catalog recipes;
    QTabBar *tabs;
    WorkspaceSplitter *splitter;
    QScrollArea *detail;
    int selectedFoodId = 0;
    int selectedRecipeId = 0;
    quint64 foodListRequestId = 0;
    quint64 recipeListRequestId = 0;
    quint64 detailRequestId = 0;
};

#endif // DESKTOP_NUTRITIONVIEW_H
