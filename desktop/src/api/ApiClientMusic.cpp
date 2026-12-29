#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTimer>

#include <utility>

namespace {
TrackResearchTasks parseResearchTasks(const QJsonObject &track) {
    return {
        .findSimilarTracks = track["find_similar_tracks"].toBool(),
        .findOriginalVersion = track["find_original_version"].toBool(),
        .exploreYouTubeChannel = track["explore_youtube_channel"].toBool(),
    };
}

std::vector<TrackOption> parseOptions(const QJsonArray &options, const char *nameKey = "name") {
    std::vector<TrackOption> parsed;
    for (const auto &option : options) {
        const QJsonObject item = option.toObject();
        parsed.push_back({item["id"].toInt(), item[nameKey].toString()});
    }
    return parsed;
}

std::vector<MusicGenre> parseGenres(const QJsonArray &genres) {
    std::vector<MusicGenre> parsed;
    for (const auto &genre : genres) {
        const QJsonObject item = genre.toObject();
        const QJsonValue parentId = item["parent_id"];
        parsed.push_back({
            .id = item["id"].toInt(),
            .name = item["name"].toString(),
            .parentId = parentId.isDouble() ? std::optional{parentId.toInt()} : std::nullopt,
            .isParent = item["is_parent"].toBool(),
            .usageCount = item["usage_count"].toInteger(),
            .coOccurrenceCount = item["co_occurrence_count"].toInteger(),
        });
    }
    return parsed;
}

QJsonArray encodeGenreIds(const std::vector<int> &genreIds) {
    QJsonArray encoded;
    for (const int id : genreIds) {
        encoded.append(id);
    }
    return encoded;
}
}

void ApiClient::getMusicTracks(QObject &context,
                               std::function<void(const std::vector<TrackListItem> &)> received) {
    auto *reply = getData(PATH_MUSIC, false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Musiktitel laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Musiktitel laden: Unerwartetes Datenformat");
            return;
        }

        std::vector<TrackListItem> tracks;
        for (const auto &value : response.array()) {
            const QJsonObject track = value.toObject();
            std::vector<TrackListGenre> genres;
            for (const auto &genreValue : track["genres"].toArray()) {
                const QJsonObject genre = genreValue.toObject();
                const QJsonValue id = genre["id"];
                const QJsonValue name = genre["name"];
                const QJsonValue parentName = genre["parent_name"];
                if (!id.isDouble() || !name.isString() || (!parentName.isNull() && !parentName.isString())) {
                    emit requestFailed("Musiktitel laden: Unerwartetes Genreformat. Bitte das aktuelle Backend starten.");
                    return;
                }
                genres.push_back({id.toInt(), name.toString(), parentName.toString()});
            }
            QStringList tags;
            for (const auto &tag : track["tags"].toArray()) {
                tags.append(tag.toString());
            }
            QPixmap thumbnail;
            if (const auto bytes = ApiJson::toBytes(track["thumbnail"]); !bytes.isEmpty()) {
                thumbnail.loadFromData(bytes);
            }
            tracks.push_back({
                .id = track["entity_id"].toInt(),
                .title = track["title"].toString(),
                .variantName = track["variant_name"].toString(),
                .durationSeconds = track["duration"].toInt(),
                .ratingId = track["rating_id"].isDouble() ? std::optional{track["rating_id"].toInt()} : std::nullopt,
                .genreClassificationRatingId = track["genre_classification_rating_id"].toInt(),
                .researchTasks = parseResearchTasks(track),
                .channelName = track["channel_name"].toString(),
                .genres = std::move(genres),
                .tags = std::move(tags),
                .thumbnail = std::move(thumbnail),
            });
        }
        received(tracks);
    });
}

void ApiClient::getMusicRatings(QObject &context,
                                std::function<void(const std::vector<TrackOption> &)> received) {
    auto *reply = getData(QString(PATH_MUSIC) + "/ratings", false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Musikbewertungen laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Musikbewertungen laden: Unerwartetes Datenformat");
            return;
        }
        received(parseOptions(response.array()));
    });
}

void ApiClient::getAssignableMusicGenres(QObject &context,
                                         std::function<void(const std::vector<TrackOption> &)> received) {
    auto *reply = getData(QString(PATH_MUSIC) + "/genres", false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Musikgenres laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Musikgenres laden: Unerwartetes Datenformat");
            return;
        }
        received(parseOptions(response.array()));
    });
}

void ApiClient::getMusicGenreParents(QObject &context,
                                     std::function<void(const std::vector<TrackOption> &)> received) {
    auto *reply = getData(QString(PATH_MUSIC) + "/genres/parents", false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Parent-Genres laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Parent-Genres laden: Unerwartetes Datenformat");
            return;
        }
        received(parseOptions(response.array()));
    });
}

void ApiClient::createMusicGenre(const QString &name, const std::optional<int> parentId, LoadFinished finished) {
    sendChange(QString(PATH_MUSIC) + "/genres", "POST", {
        {"name", name},
        {"parent_id", parentId ? QJsonValue(*parentId) : QJsonValue(QJsonValue::Null)},
    }, &ApiClient::musicChanged, std::move(finished));
}

QNetworkReply *ApiClient::getTrackAudio(const int id, QObject &context,
                                        std::function<void(QByteArray)> received) {
    QNetworkRequest request(buildUrl(QString("%1/%2/audio").arg(PATH_MUSIC).arg(id)));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        received(requestSucceeded(reply) ? reply->readAll() : QByteArray{});
    });
    return reply;
}

void ApiClient::logPlayback(const QJsonObject &event) {
    playbackEvents.enqueue({event});
    if (playbackEvents.size() == 1) {
        sendNextPlaybackEvent();
    }
}

void ApiClient::sendNextPlaybackEvent() {
    const auto &[payload, reservedId] = playbackEvents.head();
    const QString event = payload["event"].toString();
    const bool startsSession = event == "session_started";
    const bool startsSegment = event == "segment_started";
    const bool updatesSegment = event == "segment_updated";
    if ((!startsSession && playbackSessionId == 0) || (updatesSegment && playbackSegmentId == 0)) {
        advancePlaybackEvent();
        return;
    }

    const bool reservesId = (startsSession || startsSegment) && reservedId == 0;
    const int sessionId = startsSession ? reservedId : playbackSessionId;
    const QString playbackPath = QString(PATH_MUSIC) + "/playback/";
    const QString path = reservesId
        ? playbackPath + (startsSession ? "ids/session" : "ids/segment")
        : playbackPath + QString::number(sessionId);
    QNetworkRequest request(buildUrl(path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(2000);

    QByteArray data;
    if (!reservesId) {
        QJsonObject body = payload;
        if (startsSegment || updatesSegment) {
            body["segment_id"] = startsSegment ? reservedId : playbackSegmentId;
        }
        data = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }
    auto *reply = manager.post(request, data);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, startsSession, startsSegment, reservesId, reservedId] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        bool succeeded = requestSucceeded(reply);
        reply->deleteLater();
        if (!succeeded && (status == 0 || status >= 500)) {
            QTimer::singleShot(2000, this, &ApiClient::sendNextPlaybackEvent);
            return;
        }

        if (succeeded && reservesId) {
            const int id = QJsonDocument::fromJson(reply->readAll()).object()["id"].toInt();
            if (id > 0) {
                // Retries of the start event reuse the reserved ID.
                playbackEvents.head().reservedId = id;
                sendNextPlaybackEvent();
                return;
            }
            succeeded = false;
        }

        const auto &payload = playbackEvents.head().payload;
        if (startsSession || payload["event"].toString() == "session_ended") {
            playbackSessionId = startsSession && succeeded ? reservedId : 0;
            playbackSegmentId = 0;
        } else if (startsSegment || payload["ended"].toBool()) {
            playbackSegmentId = startsSegment && succeeded ? reservedId : 0;
        }
        advancePlaybackEvent();
        if (!succeeded && status != 404) {
            const QString detail = status >= 200 && status < 300
                ? QString("Ungültige Serverantwort")
                : QString("HTTP %1").arg(status);
            emit requestFailed(QString("Wiedergabe protokollieren: %1").arg(detail));
        }
    });
}

void ApiClient::advancePlaybackEvent() {
    playbackEvents.dequeue();
    if (playbackEvents.isEmpty()) {
        emit playbackEventsFlushed();
    } else {
        QTimer::singleShot(0, this, &ApiClient::sendNextPlaybackEvent);
    }
}

void ApiClient::flushPlaybackEvents(std::function<void()> finished) {
    if (playbackEvents.isEmpty()) {
        finished();
        return;
    }
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(this, &ApiClient::playbackEventsFlushed, timer, [timer] { timer->start(0); });
    connect(timer, &QTimer::timeout, this, [timer, finished = std::move(finished)] {
        timer->deleteLater();
        finished();
    });
    timer->start(3000);
}

void ApiClient::getTrackDetails(const int id, QObject &context,
                                std::function<void(const TrackEditDetails &)> received) {
    auto *reply = getData(QString("%1/%2").arg(PATH_MUSIC).arg(id), false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Trackdetails laden", response)) {
            return;
        }
        const QJsonObject details = response.object();
        if (!details["track"].isObject()) {
            emit requestFailed("Trackdetails laden: Unerwartetes Datenformat");
            return;
        }
        const QJsonObject track = details["track"].toObject();
        const QJsonValue languageId = track["language_id"];
        const QJsonValue variantId = track["variant_id"];
        const QJsonValue parentTrackId = track["parent_track_id"];
        TrackEditDetails parsed{
            .fields = {
                .title = track["title"].toString(),
                .ratingId = track["rating_id"].isDouble() ? std::optional{track["rating_id"].toInt()} : std::nullopt,
                .genreClassificationRatingId = track["genre_classification_rating_id"].toInt(),
                .languageId = languageId.isDouble() ? std::optional{languageId.toInt()} : std::nullopt,
                .variantId = variantId.isDouble() ? std::optional{variantId.toInt()} : std::nullopt,
                .parentTrackId = parentTrackId.isDouble() ? std::optional{parentTrackId.toInt()} : std::nullopt,
                .researchTasks = parseResearchTasks(track),
                .genreIds = {},
            },
            .originalTitle = track["metadata"].toObject()["original_title"].toString(),
            .youtubeId = track["youtube_id"].toString(),
            .channelName = track["channel_name"].toString(),
            .channelUrl = track["channel_url"].toString(),
            .playCount = track["play_count"].toInteger(),
            .listeningDurationMs = track["listening_duration_ms"].toInteger(),
            .ratings = parseOptions(details["ratings"].toArray()),
            .genreClassificationRatings = parseOptions(details["genre_classification_ratings"].toArray()),
            .languages = parseOptions(details["languages"].toArray(), "display_name"),
            .variants = parseOptions(details["variants"].toArray()),
            .parentTracks = parseOptions(details["parent_tracks"].toArray(), "title"),
            .genres = parseGenres(details["genres"].toArray()),
        };
        for (const auto &genreId : track["genre_ids"].toArray()) {
            parsed.fields.genreIds.push_back(genreId.toInt());
        }
        received(parsed);
    });
}

void ApiClient::getGenreStatistics(const int trackId, const std::vector<int> &genreIds, QObject &context,
                                   std::function<void(std::vector<MusicGenre>)> received) {
    QNetworkRequest request(buildUrl(QString("%1/%2/genres/statistics").arg(PATH_MUSIC).arg(trackId)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{{"genre_ids", encodeGenreIds(genreIds)}};
    auto *reply = manager.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Genre-Statistik laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Genre-Statistik laden: Unerwartetes Datenformat");
            return;
        }
        received(parseGenres(response.array()));
    });
}

void ApiClient::updateTrack(const int id, const TrackEditFields &fields, LoadFinished finished) {
    sendChange(QString("%1/%2").arg(PATH_MUSIC).arg(id), "PATCH", {
        {"title", fields.title},
        {"rating_id", fields.ratingId ? QJsonValue(*fields.ratingId) : QJsonValue(QJsonValue::Null)},
        {"genre_classification_rating_id", fields.genreClassificationRatingId},
        {"language_id", fields.languageId ? QJsonValue(*fields.languageId) : QJsonValue(QJsonValue::Null)},
        {"variant_id", fields.variantId ? QJsonValue(*fields.variantId) : QJsonValue(QJsonValue::Null)},
        {"parent_track_id", fields.parentTrackId ? QJsonValue(*fields.parentTrackId) : QJsonValue(QJsonValue::Null)},
        {"find_similar_tracks", fields.researchTasks.findSimilarTracks},
        {"find_original_version", fields.researchTasks.findOriginalVersion},
        {"explore_youtube_channel", fields.researchTasks.exploreYouTubeChannel},
        {"genre_ids", encodeGenreIds(fields.genreIds)},
    }, &ApiClient::musicChanged, std::move(finished));
}

void ApiClient::deleteTrack(const int id, LoadFinished finished) {
    sendChange(QString("%1/%2").arg(PATH_MUSIC).arg(id), "DELETE", {}, &ApiClient::musicChanged, std::move(finished));
}

void ApiClient::importMusic(const QString &url, const bool useFirefoxCookies, QObject &context,
                            std::function<void(int, const QString &)> finished) {
    QNetworkRequest request(buildUrl(QString(PATH_MUSIC) + "/import"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    const QJsonObject payload{{"url", url}, {"use_firefox_cookies", useFirefoxCookies}};
    auto *reply = manager.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        if (requestSucceeded(reply)) {
            const auto track = QJsonDocument::fromJson(reply->readAll()).object();
            const int trackId = track["entity_id"].toInt();
            if (trackId > 0) {
                emit musicChanged();
                finished(trackId, {});
                return;
            }
        }

        switch (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()) {
            case 400:
                finished(0, "Der YouTube-Link ist ungültig.");
                break;
            case 409:
                finished(0, "Dieser Titel wurde bereits importiert.");
                break;
            case 502:
                finished(0, "Der Titel konnte nicht von YouTube heruntergeladen werden.");
                break;
            default:
                finished(0, "Der Titel konnte nicht importiert werden.");
                break;
        }
    });
}
