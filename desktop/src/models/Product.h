#pragma once

#include <QString>

#include <vector>

struct Product {
    int id = 0;
    int categoryId = 0;
    QString name;
    int imageId = 0;
    int rating = 0;
    QString ratingReason;
};

struct ProductCategory {
    int id;
    QString name;
    int parentId;
};

struct ProductSource {
    int id = 0;
    QString name;
    QString url;
    QString price;

    bool operator==(const ProductSource &) const = default;
};

struct ProductSummary {
    Product product;
    QString lowestPrice;
    std::vector<ProductSource> sources;
};

struct ProductDetails {
    Product product;
    std::vector<ProductSource> sources;
};

struct ShoppingListItem {
    int id;
    int productId;
    int blsFoodId;
    QString name;
    int quantity = 0;
    QString quantityUnit;
};

enum class ShoppingListSource { Product, BlsFood };
enum class ShoppingListStatus { Purchased = 1, Removed = 2 };

enum class PurchaseDecisionStatus { Open = 0, Decided = 1, Discarded = 2 };

struct PurchaseDecisionCandidate {
    int productId;
    QString note;
};

struct PurchaseDecision {
    int id = 0;
    QString name;
    QString description;
    QString budget;
    PurchaseDecisionStatus status = PurchaseDecisionStatus::Open;
    std::vector<PurchaseDecisionCandidate> candidates;
};
