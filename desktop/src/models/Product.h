#pragma once

#include <QJsonObject>
#include <QString>
#include <QUrl>

#include <optional>
#include <vector>

struct Product {
    int id = 0;
    int categoryId = 0;
    QString name;
    QString brand;
    QString gtin;
    int imageId = 0;
    std::optional<double> price;
    int rating = 0;
    QString ratingReason;
};

struct ProductCategory {
    int id;
    QString name;
    int parentId;
};

struct ProductImportPreview {
    Product product;
    QJsonObject nutrition;
    QUrl imageUrl;
    QString quantity;
};

struct ShoppingListItem {
    int id;
    int productId;
    QString name;
    QString brand;
};

enum class ShoppingListStatus { Purchased = 1, Removed = 2 };

enum class PurchaseDecisionStatus { Open = 0, Decided = 1, Discarded = 2 };

struct PurchaseDecision {
    int id = 0;
    QString name;
    QString description;
    PurchaseDecisionStatus status = PurchaseDecisionStatus::Open;
    std::vector<int> productIds;
};
