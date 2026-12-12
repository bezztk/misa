#ifndef DESKTOP_NUTRITIONVIEW_H
#define DESKTOP_NUTRITIONVIEW_H

#include <QWidget>

class ApiClient;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class WorkspaceSplitter;
struct FoodDetails;

class NutritionView final : public QWidget {
public:
    explicit NutritionView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    void loadFoods();
    void selectFood(int foodId);
    void showDetails(const FoodDetails &food);

    ApiClient &apiClient;
    QLineEdit *search;
    QListWidget *list;
    QLabel *count;
    WorkspaceSplitter *splitter;
    QScrollArea *detail;
    int selectedFoodId = 0;
    quint64 listRequestId = 0;
    quint64 detailRequestId = 0;
};

#endif // DESKTOP_NUTRITIONVIEW_H
