#pragma once

#include "../models/Product.h"

#include <QWidget>

#include <vector>

class ApiClient;
class QComboBox;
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
    void addProductToShoppingList(int id, QLabel &statusLabel);
    void finishSelectedItem(ShoppingListStatus status);
    void loadDecisions(int selected = 0);
    void renderDecisions(int selected);
    void renderDecisionProducts();
    const PurchaseDecision *selectedDecision() const;
    void editDecision(PurchaseDecision decision);
    void finishDecision(PurchaseDecisionStatus status);
    void changeDecisionProduct(bool add);
    void finishDecisionChange(bool success, const QString &error, int selected = 0);

    ApiClient &apiClient;
    std::vector<Product> products;
    std::vector<ProductCategory> categories;
    std::vector<PurchaseDecision> decisions;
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
    QComboBox *decisionFilter;
    QTableWidget *decisionTable;
    QTableWidget *comparisonTable;
    QLabel *decisionStatus;
    QLabel *decisionDescription;
    QLabel *comparisonEmpty;
    QPushButton *createDecisionButton;
    QPushButton *editDecisionButton;
    QPushButton *finishDecisionButton;
    QPushButton *addAlternativeButton;
    QPushButton *removeAlternativeButton;
    QPushButton *addAlternativeToListButton;
    int shoppingRequest = 0;
    int productRequest = 0;
    int categoryRequest = 0;
    int decisionRequest = 0;
    int comparisonVersion = 0;
    bool categoriesReady = false;
    bool productsReady = false;
    bool openingEditor = false;
    bool changingShopping = false;
    bool loadingDecisions = false;
    bool changingDecision = false;
};
