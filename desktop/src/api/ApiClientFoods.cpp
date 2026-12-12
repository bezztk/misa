#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

namespace {
std::optional<double> amount(const QJsonValue &value) {
    return value.isDouble() ? std::optional{value.toDouble()} : std::nullopt;
}

std::vector<FoodNutrientGroup> nutrientGroups(const QJsonObject &nutrient) {
    std::vector<FoodNutrientGroup> groups;
    for (const auto &membership : nutrient["groups"].toArray()) {
        const auto group = membership.toObject();
        groups.push_back({group["name_de"].toString(), group["name_en"].toString()});
    }
    return groups;
}

RecipeSummary recipeSummary(const QJsonObject &recipe) {
    return {
        .id = recipe["id"].toInt(),
        .name = recipe["name"].toString(),
        .mediaAssetId = recipe["media_asset_id"].toInt(),
        .servings = recipe["servings"].toInt(),
        .kilocalories = amount(recipe["kilocalories"]),
        .protein = amount(recipe["protein"]),
        .fat = amount(recipe["fat"]),
        .carbohydrates = amount(recipe["carbohydrates"]),
    };
}

QString recipePath(const int id) {
    return QStringLiteral("/recipes/%1").arg(id);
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
                .groups = nutrientGroups(nutrient),
            });
        }
        received(std::move(details));
    });
}

void ApiClient::getRecipes(const QString &query, QObject &context,
                           std::function<void(std::optional<std::vector<RecipeSummary>>)> received) {
    auto url = buildUrl("/recipes");
    if (!query.isEmpty()) {
        url.setQuery(QString::fromLatin1("query=" + QUrl::toPercentEncoding(query)), QUrl::StrictMode);
    }
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Rezepte laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<RecipeSummary> recipes;
        for (const auto &entry : response.array()) {
            recipes.push_back(recipeSummary(entry.toObject()));
        }
        received(std::move(recipes));
    });
}

void ApiClient::getRecipeDetails(const int id, QObject &context,
                                 std::function<void(std::optional<RecipeDetails>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(recipePath(id))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Rezeptdetails laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto recipe = response.object();
        RecipeDetails details;
        details.recipe = recipeSummary(recipe);
        details.totalWeightGrams = recipe["total_weight_g"].toDouble();
        for (const auto &entry : recipe["ingredients"].toArray()) {
            const auto ingredient = entry.toObject();
            details.ingredients.push_back({ingredient["bls_food_id"].toInt(), ingredient["name"].toString(),
                                           ingredient["weight_g"].toDouble()});
        }
        for (const auto &entry : recipe["components"].toArray()) {
            const auto nutrient = entry.toObject();
            details.components.push_back({
                .code = nutrient["code"].toString(),
                .nameDe = nutrient["name_de"].toString(),
                .unit = nutrient["unit"].toString(),
                .amountPerServing = amount(nutrient["amount_per_serving"]),
                .amountTotal = amount(nutrient["amount_total"]),
                .groups = nutrientGroups(nutrient),
            });
        }
        received(std::move(details));
    });
}

void ApiClient::saveRecipe(const RecipeSummary &recipe, const std::vector<RecipeIngredient> &ingredients,
                           QObject &context, std::function<void(std::optional<int>)> finished) {
    QJsonArray rows;
    for (const auto &ingredient : ingredients) {
        rows.append(QJsonObject{{"bls_food_id", ingredient.blsFoodId}, {"weight_g", ingredient.weightGrams}});
    }
    const QJsonObject body{
        {"name", recipe.name},
        {"servings", recipe.servings},
        {"media_asset_id", recipe.mediaAssetId ? QJsonValue(recipe.mediaAssetId) : QJsonValue(QJsonValue::Null)},
        {"ingredients", rows},
    };
    if (recipe.id) {
        sendFileChange(buildUrl(recipePath(recipe.id)), "PUT", body, context,
            [id = recipe.id, finished = std::move(finished)](const bool success) {
                finished(success ? std::optional{id} : std::nullopt);
            });
        return;
    }
    QNetworkRequest request(buildUrl("/recipes"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        const int id = readJson(reply, "Rezept erstellen", response) ? response.object()["id"].toInt() : 0;
        finished(id ? std::optional{id} : std::nullopt);
    });
}

void ApiClient::deleteRecipe(const int id, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(recipePath(id)), "DELETE", {}, context, std::move(finished));
}
