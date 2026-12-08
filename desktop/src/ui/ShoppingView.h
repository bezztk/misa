#pragma once

#include "../models/Product.h"

#include <QHash>
#include <QSet>
#include <QWidget>

#include <vector>

class ApiClient;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QVBoxLayout;

class ShoppingView final : public QWidget {
    Q_OBJECT

public:
    explicit ShoppingView(ApiClient &apiClient, QWidget *parent = nullptr);

    void createProduct();
    void createCategory();
    void createDecision();

signals:
    void toastRequested(const QString &message);

private:
    void loadProducts();
    void loadCategories(int expandedParent = 0);
    void loadShoppingList();
    void loadDecisions(int selectedId = 0);
    void renderProducts();
    void filterProducts();
    void renderCategoryTree(int expandedParent = 0);
    void updateCategoryCounts();
    void showCategoryMenu(const QPoint &position);
    void editCategory(int id, int parentId, const QString &name);
    void deleteCategory(int id, const QString &name);
    void renderShoppingList();
    void renderDecisions(int selectedId);
    void renderDecisionDetail();
    void appendCatalogProductRow(const ProductSummary &entry);
    QWidget *createDecisionCard(const ProductSummary &entry, int decisionId, const QString &note, QWidget *parent);
    QWidget *createProductImage(int imageId, QWidget *parent, const QSize &size);
    void attachProductMenu(QWidget &row, const Product &product, int decisionId = 0, const QString &note = {});
    void showProductMenu(const Product &product, int decisionId, const QString &note, const QPoint &position);
    void changeProductImage(int productId, bool remove);
    void showDecisionMenu(const PurchaseDecision &decision, const QPoint &position);
    void openProductEditor(int id);
    void openProductSourcesEditor(int id);
    void showEditorWithCategories(Product product);
    void deleteProduct(const Product &product);
    void addProductToShoppingList(int id);
    void editShoppingQuantity(const ShoppingListItem &item);
    void finishShoppingItem(int id, ShoppingListStatus status);
    void editDecision(PurchaseDecision decision);
    void deleteDecision(const PurchaseDecision &decision);
    void finishDecision(int id, PurchaseDecisionStatus status);
    void addDecisionProduct(const PurchaseDecision &decision);
    void editDecisionProductNote(int decisionId, const Product &product, const QString &note);
    void changeDecisionProduct(int decisionId, int productId, bool add);
    void finishDecisionChange(bool success, const QString &error, int selectedId = 0);

    ApiClient &apiClient;
    std::vector<ProductSummary> products;
    std::vector<ProductCategory> categories;
    QHash<int, QString> categoryPaths;
    std::vector<ShoppingListItem> shoppingItems;
    std::vector<PurchaseDecision> decisions;
    QSet<int> changingShoppingItems;
    QSet<int> changingProductImages;
    QVBoxLayout *productRows;
    QVBoxLayout *shoppingRows;
    QVBoxLayout *decisionRows;
    QTreeWidget *decisionNav;
    QWidget *productHeader;
    QLineEdit *search;
    QTreeWidget *categoryTree;
    QLabel *productStatus;
    QLabel *shoppingStatus;
    QLabel *decisionStatus;
    QLabel *productEmpty;
    QLabel *shoppingEmpty;
    QLabel *shoppingTotal;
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
