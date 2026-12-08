#include "ApiClient.h"

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

namespace {
int httpStatus(const QNetworkReply &reply) {
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

Product parseProduct(const QJsonObject &data) {
    const auto price = data.value("price");
    return {
        .id = data.value("id").toInt(),
        .categoryId = data.value("category_id").toInt(),
        .name = data.value("name").toString(),
        .brand = data.value("brand").toString(),
        .gtin = data.value("gtin").toString(),
        .imageId = data.value("image_id").toInt(),
        .price = price.isDouble() ? std::optional(price.toDouble()) : std::nullopt,
        .rating = data.value("rating").toInt(),
        .ratingReason = data.value("rating_reason").toString()
    };
}

QJsonValue optionalText(const QString &value) {
    return value.trimmed().isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(value);
}

QJsonValue optionalId(const int value) {
    return value ? QJsonValue(value) : QJsonValue(QJsonValue::Null);
}
}

void ApiClient::getShoppingData(const QString &path, QObject &context,
                               std::function<void(int, QJsonDocument)> finished) {
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(25000);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        const int status = httpStatus(*reply);
        const auto data = reply->error() == QNetworkReply::NoError
            ? QJsonDocument::fromJson(reply->readAll()) : QJsonDocument();
        finished(status, data);
    });
}

void ApiClient::sendShoppingChange(const QString &path, const QByteArray &method, const QJsonObject &body,
                                  QObject &context, std::function<void(int, QJsonDocument)> finished) {
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(20000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = manager.sendCustomRequest(request, method, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        const int status = httpStatus(*reply);
        if (reply->error() != QNetworkReply::NoError) {
            finished(status >= 400 ? status : 0, {});
            return;
        }
        finished(status, QJsonDocument::fromJson(reply->readAll()));
    });
}

void ApiClient::getProducts(QObject &context, std::function<void(std::optional<std::vector<Product>>)> finished) {
    getShoppingData("/products", context, [finished = std::move(finished)](const int status, const QJsonDocument &data) {
        if (status != 200 || !data.isArray()) {
            finished(std::nullopt);
            return;
        }
        std::vector<Product> products;
        for (const auto &item : data.array()) {
            products.push_back(parseProduct(item.toObject()));
        }
        finished(std::move(products));
    });
}

void ApiClient::getProductCategories(QObject &context,
                                     std::function<void(std::optional<std::vector<ProductCategory>>)> finished) {
    getShoppingData("/product-categories", context,
        [finished = std::move(finished)](const int status, const QJsonDocument &data) {
            if (status != 200 || !data.isArray()) {
                finished(std::nullopt);
                return;
            }
            std::vector<ProductCategory> categories;
            for (const auto &item : data.array()) {
                const auto category = item.toObject();
                categories.push_back({category.value("id").toInt(), category.value("name").toString(),
                                      category.value("parent_id").toInt()});
            }
            finished(std::move(categories));
        });
}

void ApiClient::saveProductCategory(const int id, const int parentId, const QString &name, QObject &context,
                                    std::function<void(bool)> finished) {
    QJsonObject body{{"name", name}};
    if (!id) {
        body.insert("parent_id", optionalId(parentId));
    }
    sendShoppingChange(id ? QString("/product-categories/%1").arg(id) : "/product-categories",
        id ? "PUT" : "POST", body, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) {
            finished(status == 201 || status == 204);
        });
}

void ApiClient::deleteProductCategory(const int id, QObject &context, std::function<void(int)> finished) {
    sendShoppingChange(QString("/product-categories/%1").arg(id), "DELETE", {}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::getFoodItem(const int productId, QObject &context, std::function<void(bool, QJsonObject)> finished) {
    getShoppingData(QString("/products/%1/food-item").arg(productId), context,
        [finished = std::move(finished)](const int status, const QJsonDocument &data) {
            finished(status == 404 || (status == 200 && data.isObject()), data.object());
        });
}

void ApiClient::lookupProduct(const QString &gtin, QObject &context,
                              std::function<void(int, ProductImportPreview)> finished) {
    getShoppingData("/products/import/" + gtin, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &data) {
            if (status != 200 || !data.isObject()) {
                finished(status == 200 ? 0 : status, {});
                return;
            }
            const auto response = data.object();
            finished(status, {parseProduct(response), response.value("nutrition").toObject(),
                              QUrl(response.value("image_url").toString()), response.value("quantity").toString()});
        });
}

void ApiClient::saveProduct(const Product &product, const QJsonObject &nutrition, QObject &context,
                            std::function<void(int)> finished) {
    QJsonObject body{
        {"category_id", optionalId(product.categoryId)},
        {"name", product.name},
        {"brand", optionalText(product.brand)},
        {"gtin", optionalText(product.gtin)},
        {"image_id", optionalId(product.imageId)},
        {"price", product.price ? QJsonValue(*product.price) : QJsonValue(QJsonValue::Null)},
        {"rating", optionalId(product.rating)},
        {"rating_reason", optionalText(product.ratingReason)}
    };
    if (!nutrition.isEmpty()) {
        body.insert("nutrition", nutrition);
    }
    sendShoppingChange(product.id ? QString("/products/%1").arg(product.id) : "/products",
        product.id ? "PUT" : "POST", body, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::deleteProduct(const int id, QObject &context, std::function<void(int)> finished) {
    sendShoppingChange(QString("/products/%1").arg(id), "DELETE", {}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::getProductImage(const QUrl &url, QObject &context, std::function<void(QImage)> finished) {
    const QString host = url.host();
    if (!url.isValid() || url.scheme() != "https"
        || !(host.endsWith(".openfoodfacts.org") || host.endsWith(".openbeautyfacts.org")
             || host.endsWith(".openpetfoodfacts.org") || host.endsWith(".openproductsfacts.org"))) {
        finished({});
        return;
    }
    QNetworkRequest request(url);
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        finished(reply->error() == QNetworkReply::NoError ? QImage::fromData(reply->readAll()) : QImage());
    });
}

void ApiClient::uploadProductImage(const QImage &image, QObject &context, std::function<void(int)> finished) {
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) {
        finished(0);
        return;
    }
    QUrl url = buildUrl("/media-assets");
    url.setQuery("filename=produktbild.png");
    QNetworkRequest request(url);
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(45000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "image/png");
    auto *reply = manager.post(request, png);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        const auto data = QJsonDocument::fromJson(reply->readAll());
        finished(httpStatus(*reply) == 201 ? data.object().value("id").toInt() : 0);
    });
}

void ApiClient::getShoppingList(QObject &context,
                                std::function<void(std::optional<std::vector<ShoppingListItem>>)> finished) {
    getShoppingData("/shopping-list", context, [finished = std::move(finished)](const int status, const QJsonDocument &data) {
        if (status != 200 || !data.isArray()) {
            finished(std::nullopt);
            return;
        }
        std::vector<ShoppingListItem> items;
        for (const auto &value : data.array()) {
            const auto item = value.toObject();
            items.push_back({item.value("id").toInt(), item.value("product_id").toInt(),
                             item.value("name").toString(), item.value("brand").toString()});
        }
        finished(std::move(items));
    });
}

void ApiClient::addShoppingListItem(const int productId, QObject &context, std::function<void(int)> finished) {
    sendShoppingChange("/shopping-list", "POST", {{"product_id", productId}}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::finishShoppingListItem(const int itemId, const ShoppingListStatus status, QObject &context,
                                       std::function<void(int)> finished) {
    sendShoppingChange(QString("/shopping-list/%1").arg(itemId), "PATCH", {{"status", static_cast<int>(status)}},
        context, [finished = std::move(finished)](const int code, const QJsonDocument &) { finished(code); });
}

void ApiClient::getPurchaseDecisions(QObject &context,
                                     std::function<void(std::optional<std::vector<PurchaseDecision>>)> finished) {
    getShoppingData("/purchase-decisions", context,
        [finished = std::move(finished)](const int status, const QJsonDocument &data) {
            if (status != 200 || !data.isArray()) {
                finished(std::nullopt);
                return;
            }
            std::vector<PurchaseDecision> decisions;
            for (const auto &value : data.array()) {
                const auto item = value.toObject();
                auto &decision = decisions.emplace_back(
                    item.value("id").toInt(), item.value("name").toString(), item.value("description").toString(),
                    static_cast<PurchaseDecisionStatus>(item.value("status").toInt()));
                for (const auto &id : item.value("product_ids").toArray()) {
                    decision.productIds.push_back(id.toInt());
                }
            }
            finished(std::move(decisions));
        });
}

void ApiClient::savePurchaseDecision(const PurchaseDecision &decision, QObject &context,
                                     std::function<void(int)> finished) {
    const int id = decision.id;
    sendShoppingChange(id ? QString("/purchase-decisions/%1").arg(id) : "/purchase-decisions",
        id ? "PUT" : "POST", {{"name", decision.name}, {"description", optionalText(decision.description)}},
        context, [finished = std::move(finished), id](const int status, const QJsonDocument &data) {
            finished(status == 201 ? data.object().value("id").toInt() : status == 204 ? id : 0);
        });
}

void ApiClient::finishPurchaseDecision(const int id, const PurchaseDecisionStatus status, QObject &context,
                                       std::function<void(bool)> finished) {
    sendShoppingChange(QString("/purchase-decisions/%1").arg(id), "PATCH", {{"status", static_cast<int>(status)}},
        context, [finished = std::move(finished)](const int code, const QJsonDocument &) { finished(code == 204); });
}

void ApiClient::deletePurchaseDecision(const int id, QObject &context, std::function<void(bool)> finished) {
    sendShoppingChange(QString("/purchase-decisions/%1").arg(id), "DELETE", {}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status == 204); });
}

void ApiClient::changePurchaseDecisionProduct(const int decisionId, const int productId, const bool add,
                                              QObject &context, std::function<void(bool)> finished) {
    sendShoppingChange(QString("/purchase-decisions/%1/products/%2").arg(decisionId).arg(productId),
        add ? "PUT" : "DELETE", {}, context,
        [finished = std::move(finished)](const int code, const QJsonDocument &) { finished(code == 204); });
}
