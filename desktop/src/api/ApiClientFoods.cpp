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
                .name = food["name"].toString(),
                .protein = amount(food["protein"]),
                .fat = amount(food["fat"]),
                .carbohydrates = amount(food["carbohydrates"]),
            });
        }
        received(std::move(foods));
    });
}
