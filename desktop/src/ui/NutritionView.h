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

class NutritionView final : public QWidget {
public:
    explicit NutritionView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createRecipe();

private:
    struct Catalog {
        QLineEdit *search;
        QListWidget *list;
        QLabel *count;
    };

    Catalog createCatalog(QWidget &page, const QString &name);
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
    QTabBar *tabs;
    WorkspaceSplitter *splitter;
    QScrollArea *detail;
    int selectedFoodId = 0;
    int selectedRecipeId = 0;
    quint64 foodListRequestId = 0;
    quint64 recipeListRequestId = 0;
    quint64 detailRequestId = 0;
    bool recipeActionPending = false;
};

#endif // DESKTOP_NUTRITIONVIEW_H
