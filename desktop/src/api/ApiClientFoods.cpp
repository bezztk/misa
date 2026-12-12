#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

namespace {
std::optional<double> amount(const QJsonValue &value) {
    return value.isDouble() ? std::optional{value.toDouble()} : std::nullopt;
}
}

void ApiClient::getFoods(const QString &query, QObject &context,
                         std::function<void(std::optional<std::vector<FoodSummary>>)> received) {
    auto url = buildUrl("/foods");
    if (!query.isEmpty()) {
        url.setQuery(QString::fromLatin1("query=" + QUrl::toPercentEncoding(query)), QUrl::StrictMode);
    }

    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Lebensmittel laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }

        const auto entries = response.array();
        std::vector<FoodSummary> foods;
        foods.reserve(entries.size());
        for (const auto &entry : entries) {
            const auto food = entry.toObject();
            foods.push_back({
                .id = food["id"].toInt(),
                .name = food["name"].toString(),
                .kilocalories = amount(food["kilocalories"]),
                .protein = amount(food["protein"]),
                .fat = amount(food["fat"]),
                .carbohydrates = amount(food["carbohydrates"]),
            });
        }
        received(std::move(foods));
    });
}

void ApiClient::getFoodDetails(const int foodId, QObject &context,
                               std::function<void(std::optional<FoodDetails>)> received) {
    const auto url = buildUrl(QStringLiteral("/foods/%1").arg(foodId));
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Lebensmitteldetails laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }

        const auto food = response.object();
        FoodDetails details{
            .blsCode = food["bls_code"].toString(),
            .nameDe = food["name_de"].toString(),
            .nameEn = food["name_en"].toString(),
            .note = food["note"].toString(),
            .components = {},
        };
        const auto components = food["components"].toArray();
        details.components.reserve(components.size());
        for (const auto &entry : components) {
            const auto nutrient = entry.toObject();
            std::vector<FoodNutrientGroup> groups;
            const auto memberships = nutrient["groups"].toArray();
            for (const auto &membership : memberships) {
                const auto group = membership.toObject();
                groups.push_back({group["name_de"].toString(), group["name_en"].toString()});
            }
            details.components.push_back({
                .code = nutrient["code"].toString(),
                .nameDe = nutrient["name_de"].toString(),
                .nameEn = nutrient["name_en"].toString(),
                .unit = nutrient["unit"].toString(),
                .sortOrder = nutrient["sort_order"].toInt(),
                .formula = nutrient["formula"].toString(),
                .formulaApplication = nutrient["formula_application"].toString(),
                .amountPer100g = amount(nutrient["amount_per_100_g"]),
                .valueMarker = nutrient["value_marker"].toString(),
                .provenance = nutrient["provenance"].toString(),
                .reference = nutrient["reference"].toString(),
                .groups = std::move(groups),
            });
        }
        received(std::move(details));
    });
}
