#pragma once

#include "../models/Product.h"

#include <QWidget>

#include <vector>

class ApiClient;
class QLabel;
class QLineEdit;
class QListWidget;
class QVBoxLayout;

class ShoppingView final : public QWidget {
public:
    explicit ShoppingView(ApiClient &apiClient, QWidget *parent = nullptr);

    void createProduct();
    void importProduct();
    void manageCategories();
    void createDecision();

private:
    void loadProducts();
    void loadCategories(QListWidget *categoryList = nullptr);
    void loadShoppingList();
    void loadDecisions();
    void renderProducts();
    void filterProducts();
    void renderShoppingList();
    void renderDecisions();
    void appendProductRow(QVBoxLayout &list, const Product &product, int decisionId = 0);
    QWidget *createProductImage(int imageId, QWidget *parent);
    void showProductMenu(const Product &product, int decisionId, const QPoint &position);
    void showDecisionMenu(const PurchaseDecision &decision, const QPoint &position);
    void openProductEditor(ProductImportPreview value);
    void showEditorWithCategories(ProductImportPreview value);
    void deleteProduct(const Product &product);
    void addProductToShoppingList(int id, QLabel &statusLabel);
    void finishShoppingItem(int id, ShoppingListStatus status);
    void editDecision(PurchaseDecision decision);
    void deleteDecision(const PurchaseDecision &decision);
    void finishDecision(int id, PurchaseDecisionStatus status);
    void addDecisionProduct(const PurchaseDecision &decision);
    void changeDecisionProduct(int decisionId, int productId, bool add);
    void finishDecisionChange(bool success, const QString &error);

    ApiClient &apiClient;
    std::vector<Product> products;
    std::vector<ProductCategory> categories;
    std::vector<ShoppingListItem> shoppingItems;
    std::vector<PurchaseDecision> decisions;
    std::vector<int> finishingItems;
    QVBoxLayout *productRows;
    QVBoxLayout *shoppingRows;
    QVBoxLayout *decisionRows;
    QLineEdit *search;
    QLabel *productStatus;
    QLabel *shoppingStatus;
    QLabel *decisionStatus;
    QLabel *productEmpty;
    QLabel *shoppingEmpty;
    QLabel *decisionEmpty;
    int shoppingRequest = 0;
    int productRequest = 0;
    int categoryRequest = 0;
    int decisionRequest = 0;
    bool productsReady = false;
    bool openingEditor = false;
    bool addingToShopping = false;
    bool loadingDecisions = false;
    bool changingDecision = false;
};
