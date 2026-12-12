#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QPixmap>
#include <QUrlQuery>

#include <utility>

namespace {
DanceFields parseDanceFields(const QJsonObject &item) {
    const auto currentLevel = item["current_level_id"];
    const auto targetLevel = item["target_level_id"];
    const auto notes = item["notes"];
    return {
        .name = item["name"].toString(),
        .isFavorite = item["is_favorite"].toBool(),
        .currentLevelId = currentLevel.isDouble() ? std::optional{currentLevel.toInt()} : std::nullopt,
        .targetLevelId = targetLevel.isDouble() ? std::optional{targetLevel.toInt()} : std::nullopt,
        .notes = notes.isString() ? std::optional{notes.toString()} : std::nullopt,
    };
}
}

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

void ApiClient::getDanceMasteryLevels(QObject &context,
                                     std::function<void(std::optional<std::vector<DanceMasteryLevel>>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/dance-mastery-levels")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Beherrschungsgrade laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<DanceMasteryLevel> levels;
        for (const auto &value : response.array()) {
            const auto item = value.toObject();
            levels.push_back({item["id"].toInt(), item["name"].toString()});
        }
        received(std::move(levels));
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
            cards.push_back({
                .entityId = item["entity_id"].toInt(),
                .genreId = item["genre_id"].toInt(),
                .danceTypeCode = item["dance_type_code"].toString(),
                .thumbnailAssetId = item["thumbnail_asset_id"].toInt(),
                .hasDanceThumbnail = item["has_thumbnail"].toBool() || item["has_front_video"].toBool(),
                .fields = parseDanceFields(item),
            });
        }
        received(std::move(cards));
    });
}

void ApiClient::getDanceThumbnail(const int entityId, QObject &context,
                                  std::function<void(const QPixmap &)> received) {
    QNetworkRequest request(buildUrl(QStringLiteral("/dances/%1/thumbnail").arg(entityId)));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setPriority(QNetworkRequest::LowPriority);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QPixmap thumbnail;
        if (requestSucceeded(reply)) thumbnail.loadFromData(reply->readAll(), "WEBP");
        received(thumbnail);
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
        DanceDetails details{
            .entityId = item["entity_id"].toInt(),
            .fields = parseDanceFields(item),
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

void ApiClient::updateDance(const int entityId, const DanceFields &fields, QObject &context,
                            std::function<void(bool)> finished) {
    const QJsonObject body{
        {"name", fields.name},
        {"is_favorite", fields.isFavorite},
        {"current_level_id", fields.currentLevelId ? QJsonValue(*fields.currentLevelId) : QJsonValue::Null},
        {"target_level_id", fields.targetLevelId ? QJsonValue(*fields.targetLevelId) : QJsonValue::Null},
        {"notes", fields.notes ? QJsonValue(*fields.notes) : QJsonValue::Null},
    };
    QNetworkRequest request(buildUrl(QStringLiteral("/dances/%1").arg(entityId)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = manager.put(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        finished(reply->error() == QNetworkReply::NoError &&
                 reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204);
    });
}
