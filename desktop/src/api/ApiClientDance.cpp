#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

#include <utility>

void ApiClient::getDanceGenres(QObject &context, std::function<void(std::optional<std::vector<DanceGenre>>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/dance-genres")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Tanzgenres laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<DanceGenre> genres;
        for (const auto &value : response.array()) {
            const auto item = value.toObject();
            genres.push_back({item["id"].toInt(), item["name"].toString()});
        }
        received(std::move(genres));
    });
}

void ApiClient::getDanceCards(const int genreId, QObject &context,
                              std::function<void(std::optional<std::vector<DanceCard>>)> received) {
    auto url = buildUrl("/dances");
    if (genreId != 0) {
        QUrlQuery query;
        query.addQueryItem("genre_id", QString::number(genreId));
        url.setQuery(query);
    }
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Tänze laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<DanceCard> cards;
        for (const auto &value : response.array()) {
            const auto item = value.toObject();
            cards.push_back({item["entity_id"].toInt(), item["name"].toString(), item["thumbnail_asset_id"].toInt()});
        }
        received(std::move(cards));
    });
}

void ApiClient::getDanceDetails(const int entityId, QObject &context,
                                std::function<void(std::optional<DanceDetails>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/dances/" + QString::number(entityId))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Tanzdetails laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto item = response.object();
        const auto targetLevel = item["target_level_id"];
        const auto notes = item["notes"];
        DanceDetails details{
            .entityId = item["entity_id"].toInt(),
            .name = item["name"].toString(),
            .isFavorite = item["is_favorite"].toBool(),
            .currentLevelId = item["current_level_id"].toInt(),
            .targetLevelId = targetLevel.isDouble() ? std::optional{targetLevel.toInt()} : std::nullopt,
            .notes = notes.isString() ? std::optional{notes.toString()} : std::nullopt,
            .tempos = {},
        };
        for (const auto &value : item["tempos"].toArray()) {
            const auto row = value.toObject();
            DanceTempo tempo{.bpm = row["bpm"].toInt(), .videos = {}};
            for (const auto &entry : row["videos"].toArray()) {
                const auto video = entry.toObject();
                tempo.videos.push_back({
                    video["camera"].toString(), video["asset_id"].toInt(),
                    QSize(video["width"].toInt(), video["height"].toInt()), video["duration_ms"].toInteger()
                });
            }
            details.tempos.push_back(std::move(tempo));
        }
        received(std::move(details));
    });
}
