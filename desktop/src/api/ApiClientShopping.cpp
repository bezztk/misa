#include "ApiClient.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

namespace {
int httpStatus(const QNetworkReply &reply) {
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

Product parseProduct(const QJsonObject &data) {
    return {
        .id = data.value("id").toInt(),
        .categoryId = data.value("category_id").toInt(),
        .name = data.value("name").toString(),
        .brand = data.value("brand").toString(),
        .imageId = data.value("image_id").toInt(),
        .rating = data.value("rating").toInt(),
        .ratingReason = data.value("rating_reason").toString()
    };
}

std::vector<ProductSource> parseSources(const QJsonObject &product) {
    std::vector<ProductSource> sources;
    for (const auto &value : product.value("sources").toArray()) {
        const auto source = value.toObject();
        sources.push_back({source.value("id").toInt(), source.value("name").toString(),
                           source.value("url").toString(), source.value("price").toString()});
    }
    return sources;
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

void ApiClient::getProducts(QObject &context, std::function<void(std::optional<std::vector<ProductSummary>>)> finished) {
    getShoppingData("/products", context, [finished = std::move(finished)](const int status, const QJsonDocument &data) {
        if (status != 200 || !data.isArray()) {
            finished(std::nullopt);
            return;
        }
        std::vector<ProductSummary> products;
        for (const auto &item : data.array()) {
            const auto product = item.toObject();
            products.push_back({parseProduct(product), product.value("lowest_price").toString(), parseSources(product)});
        }
        finished(std::move(products));
    });
}

void ApiClient::getProduct(const int id, QObject &context, std::function<void(std::optional<ProductDetails>)> finished) {
    getShoppingData(QString("/products/%1").arg(id), context,
        [finished = std::move(finished)](const int status, const QJsonDocument &data) {
            if (status != 200 || !data.isObject()) {
                finished(std::nullopt);
                return;
            }
            const auto product = data.object();
            finished(ProductDetails{parseProduct(product), parseSources(product)});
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

void ApiClient::saveProduct(const Product &product, QObject &context, std::function<void(int)> finished) {
    const QJsonObject body{
        {"category_id", optionalId(product.categoryId)},
        {"name", product.name},
        {"brand", optionalText(product.brand)},
        {"rating", optionalId(product.rating)},
        {"rating_reason", optionalText(product.ratingReason)}
    };
    sendShoppingChange(product.id ? QString("/products/%1").arg(product.id) : "/products",
        product.id ? "PUT" : "POST", body, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::saveProductSources(const int id, const std::vector<ProductSource> &sourceChanges,
                            const std::vector<int> &removedSources, QObject &context, std::function<void(int)> finished) {
    QJsonArray sources;
    for (const auto &source : sourceChanges) {
        sources.append(QJsonObject{
            {"id", optionalId(source.id)}, {"name", optionalText(source.name)},
            {"url", optionalText(source.url)}, {"price", optionalText(source.price)}
        });
    }
    QJsonArray removed;
    for (const int id : removedSources) {
        removed.append(id);
    }
    sendShoppingChange(QString("/products/%1/sources").arg(id), "PATCH",
        {{"source_changes", sources}, {"removed_source_ids", removed}}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::deleteProduct(const int id, QObject &context, std::function<void(int)> finished) {
    sendShoppingChange(QString("/products/%1").arg(id), "DELETE", {}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::setProductImage(const int id, const QString &localFile, QObject &context, LoadFinished finished) {
    const QString path = QString("/products/%1/image").arg(id);
    if (localFile.isEmpty()) {
        sendShoppingChange(path, "DELETE", {}, context,
            [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status == 204); });
        return;
    }
    QUrl url = buildUrl(path);
    const QByteArray query = "filename=" + QUrl::toPercentEncoding(QFileInfo(localFile).fileName());
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);
    QNetworkRequest request(url);
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(45000);
    uploadLocalFile(request, "PUT", localFile, context, std::move(finished));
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
                             item.value("name").toString(), item.value("brand").toString(),
                             item.value("quantity").toInt(), item.value("quantity_unit").toString()});
        }
        finished(std::move(items));
    });
}

void ApiClient::addShoppingListItem(const int productId, QObject &context, std::function<void(int)> finished) {
    sendShoppingChange("/shopping-list", "POST", {{"product_id", productId}}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status); });
}

void ApiClient::setShoppingListQuantity(const int itemId, const int quantity, const QString &unit,
                                       QObject &context, LoadFinished finished) {
    sendShoppingChange(QString("/shopping-list/%1/quantity").arg(itemId), "PUT",
        {{"quantity", optionalId(quantity)}, {"quantity_unit", optionalText(unit)}}, context,
        [finished = std::move(finished)](const int status, const QJsonDocument &) { finished(status == 204); });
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
                    item.value("budget").toString(),
                    static_cast<PurchaseDecisionStatus>(item.value("status").toInt()));
                for (const auto &value : item.value("candidates").toArray()) {
                    const auto candidate = value.toObject();
                    decision.candidates.push_back({candidate.value("product_id").toInt(), candidate.value("note").toString()});
                }
            }
            finished(std::move(decisions));
        });
}

void ApiClient::savePurchaseDecision(const PurchaseDecision &decision, QObject &context,
                                     std::function<void(int)> finished) {
    const int id = decision.id;
    sendShoppingChange(id ? QString("/purchase-decisions/%1").arg(id) : "/purchase-decisions",
        id ? "PUT" : "POST",
        {{"name", decision.name}, {"description", optionalText(decision.description)}, {"budget", optionalText(decision.budget)}},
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

void ApiClient::setPurchaseDecisionProductNote(const int decisionId, const int productId, const QString &note,
                                               QObject &context, LoadFinished finished) {
    sendShoppingChange(QString("/purchase-decisions/%1/products/%2").arg(decisionId).arg(productId),
        "PATCH", {{"note", optionalText(note)}}, context,
        [finished = std::move(finished)](const int code, const QJsonDocument &) { finished(code == 204); });
}
