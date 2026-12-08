#include "ApiClient.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPixmap>
#include <QUrlQuery>

#include <utility>

namespace {
QString assetPath(const int id) {
    return "/media-assets/" + QString::number(id);
}

QString albumPath(const int id) {
    return "/media-albums/" + QString::number(id);
}

QString filterValue(const MediaAssetFilter filter) {
    switch (filter) {
        case MediaAssetFilter::All: return "all";
        case MediaAssetFilter::Favorites: return "favorites";
        case MediaAssetFilter::Unassigned: return "unassigned";
        case MediaAssetFilter::Album: return "album";
        case MediaAssetFilter::Icons: return "icons";
    }
    return {};
}

QJsonArray assetSelection(const QList<int> &ids) {
    QJsonArray selection;
    for (const int id : ids) {
        selection.append(id);
    }
    return selection;
}
}

void ApiClient::getMediaAssets(const MediaAssetFilter filter, const int albumId, const int before,
        QObject &context, std::function<void(std::optional<MediaAssetPage>)> received) {
    QUrl url = buildUrl("/media-assets");
    QUrlQuery query;
    query.addQueryItem("filter", filterValue(filter));
    if (filter == MediaAssetFilter::Album) query.addQueryItem("album_id", QString::number(albumId));
    if (before) query.addQueryItem("before", QString::number(before));
    url.setQuery(query);
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument document;
        if (!readJson(reply, "Galerie laden", document) || !document.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto response = document.object();
        MediaAssetPage page;
        page.next = response["next"].toInt();
        for (const auto &item : response["assets"].toArray()) {
            const auto asset = item.toObject();
            QPixmap icon;
            if (const auto data = asset["data"].toString(); !data.isEmpty()) {
                icon.loadFromData(QByteArray::fromBase64(data.toLatin1()), "PNG");
                if (icon.width() > 128 || icon.height() > 128) {
                    icon = icon.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
            }
            page.assets.push_back({asset["id"].toInt(), asset["album_id"].toInt(),
                asset["filename"].toString(), asset["mime_type"].toString(),
                asset["media_type"].toString(),
                asset["duration_ms"].toInteger(), asset["is_favorite"].toBool(),
                QDateTime::fromString(asset["added_at"].toString(), Qt::ISODate).toLocalTime().date(),
                std::move(icon)});
        }
        received(std::move(page));
    });
}

void ApiClient::getMediaAlbums(QObject &context, std::function<void(std::vector<MediaAlbum>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/media-albums")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument document;
        if (!readJson(reply, "Alben laden", document) || !document.isArray()) {
            return;
        }
        std::vector<MediaAlbum> albums;
        for (const auto &item : document.array()) {
            const auto album = item.toObject();
            albums.push_back({album["id"].toInt(), album["name"].toString(),
                album["is_system"].toBool(), album["system_key"].toString()});
        }
        received(std::move(albums));
    });
}

void ApiClient::importMediaAsset(const QString &localFile, QObject &context, LoadFinished finished, const bool icon) {
    QUrl url = buildUrl("/media-assets");
    QByteArray query = "filename=" + QUrl::toPercentEncoding(QFileInfo(localFile).fileName());
    if (icon) query.append("&system_album=icons");
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);
    uploadLocalFile(QNetworkRequest(url), "POST", localFile, context, std::move(finished));
}

void ApiClient::getMediaThumbnail(const int id, QObject &context, std::function<void(const QPixmap &)> received) {
    getImageThumbnail(assetPath(id) + "/thumbnail", context, std::move(received));
}

void ApiClient::getImageThumbnail(const QString &path, QObject &context, std::function<void(const QPixmap &)> received) {
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QPixmap thumbnail;
        if (requestSucceeded(reply)) {
            thumbnail.loadFromData(reply->readAll(), "JPEG");
        }
        received(thumbnail);
    });
}

void ApiClient::renameMediaIcon(const int id, const QString &filename, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(assetPath(id) + "/filename"), "PATCH", {{"filename", filename}},
                   context, std::move(finished));
}

QUrl ApiClient::mediaAssetUrl(const int id) {
    return buildUrl(assetPath(id) + "/original");
}

void ApiClient::downloadMediaAsset(const int id, const QString &localFile) {
    downloadLocalFile(mediaAssetUrl(id), localFile);
}

void ApiClient::downloadMediaImage(const int id, const QString &localFile, LoadFinished finished) {
    downloadLocalFile(buildUrl(assetPath(id) + "/image-preview"), localFile, std::move(finished));
}

void ApiClient::setMediaAssetFavorite(const int id, const bool favorite, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(assetPath(id)), "PATCH", {{"is_favorite", favorite}}, context, std::move(finished));
}

void ApiClient::assignMediaAssets(const QList<int> &ids, const int albumId, QObject &context, LoadFinished finished) {
    const QJsonValue album = albumId ? QJsonValue(albumId) : QJsonValue(QJsonValue::Null);
    sendFileChange(buildUrl("/media-assets/album"), "PUT", {{"ids", assetSelection(ids)}, {"album_id", album}},
                   context, std::move(finished));
}

void ApiClient::deleteMediaAssets(const QList<int> &ids, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl("/media-assets"), "DELETE", {{"ids", assetSelection(ids)}}, context, std::move(finished));
}

void ApiClient::saveMediaAlbum(const int id, const QString &name, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(id ? albumPath(id) : "/media-albums"), id ? "PATCH" : "POST", {{"name", name}},
                   context, std::move(finished));
}

void ApiClient::deleteMediaAlbum(const int id, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(albumPath(id)), "DELETE", {}, context, std::move(finished));
}
