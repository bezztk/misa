#pragma once

#include "../models/Product.h"

#include <QWidget>

#include <vector>

class ApiClient;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class ShoppingView final : public QWidget {
public:
    explicit ShoppingView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    void loadProducts();
    void loadCategories();
    void loadShoppingList();
    void renderProducts();
    void updateActions();
    void createCategory();
    void openEditor(ProductImportPreview value);
    void editProduct();
    void addSelectedProduct();
    void finishSelectedItem(ShoppingListStatus status);

    ApiClient &apiClient;
    std::vector<Product> products;
    std::vector<ProductCategory> categories;
    QTableWidget *productTable;
    QTableWidget *shoppingTable;
    QLineEdit *search;
    QLabel *productStatus;
    QLabel *shoppingStatus;
    QLabel *productEmpty;
    QLabel *shoppingEmpty;
    QPushButton *createProductButton;
    QPushButton *importProductButton;
    QPushButton *categoryButton;
    QPushButton *editButton;
    QPushButton *addToList;
    QPushButton *purchaseButton;
    QPushButton *removeButton;
    int shoppingRequest = 0;
    int productRequest = 0;
    int categoryRequest = 0;
    bool categoriesReady = false;
    bool openingEditor = false;
    bool changingShopping = false;
};
