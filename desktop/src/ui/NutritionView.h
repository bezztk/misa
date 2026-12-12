#ifndef DESKTOP_NUTRITIONVIEW_H
#define DESKTOP_NUTRITIONVIEW_H

#include <QWidget>

class ApiClient;
class QLabel;
class QLineEdit;
class QListWidget;

class NutritionView final : public QWidget {
public:
    explicit NutritionView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    void loadFoods();

    ApiClient &apiClient;
    QLineEdit *search;
    QListWidget *list;
    QLabel *status;
    quint64 requestId = 0;
};

#endif // DESKTOP_NUTRITIONVIEW_H
