#include "ApiClient.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPixmap>
#include <QPointer>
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
        case MediaAssetFilter::DanceVideos: return "dance_videos";
        case MediaAssetFilter::Album: return "album";
        case MediaAssetFilter::Icons: return "icons";
        case MediaAssetFilter::Artworks: return "artworks";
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

QUrl assetListUrl(QUrl url, const MediaAssetFilter filter, const int albumId, const QString &title, const int before = 0) {
    QUrlQuery query;
    query.addQueryItem("filter", filterValue(filter));
    if (filter == MediaAssetFilter::Album) query.addQueryItem("album_id", QString::number(albumId));
    if (!title.isEmpty()) query.addQueryItem("title", QString::fromLatin1(QUrl::toPercentEncoding(title)));
    if (before) query.addQueryItem("before", QString::number(before));
    url.setQuery(query);
    return url;
}
}

void ApiClient::getMediaAssets(const MediaAssetFilter filter, const int albumId, const int before,
        QObject &context, std::function<void(std::optional<MediaAssetPage>)> received,
        const QString &title, const std::vector<QList<int>> &tagClauses) {
    const auto path = tagClauses.empty() ? "/media-assets" : "/media-assets/search";
    QNetworkRequest request(assetListUrl(buildUrl(path), filter, albumId, title, before));
    QNetworkReply *reply;
    if (tagClauses.empty()) {
        reply = manager.get(request);
    } else {
        QJsonArray clauses;
        for (const auto &alternatives : tagClauses) {
            clauses.append(assetSelection(alternatives));
        }
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = manager.post(request, QJsonDocument(clauses).toJson(QJsonDocument::Compact));
    }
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
            if (const auto data = asset["icon"].toString(); !data.isEmpty()) {
                icon.loadFromData(QByteArray::fromBase64(data.toLatin1()), "WEBP");
            }
            page.assets.push_back({asset["id"].toInt(), asset["album_id"].toInt(),
                asset["filename"].toString(), asset["mime_type"].toString(),
                asset["media_type"].toString(),
                asset["duration_ms"].toInteger(), asset["is_favorite"].toBool(),
                QDateTime::fromString(asset["added_at"].toString(), Qt::ISODate).toLocalTime().date(),
                std::move(icon), asset["artwork_title"].toString(), asset["title"].toString(),
                asset["source_url"].toString()});
        }
        received(std::move(page));
    });
}

void ApiClient::getMediaAssetTagEntries(const MediaAssetFilter filter, const int albumId, const QString &title,
        QObject &context, std::function<void(std::vector<QList<int>>)> received) {
    const auto url = assetListUrl(buildUrl("/media-assets/tag-entries"), filter, albumId, title);
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument document;
        if (!readJson(reply, "Galerie-Tags laden", document) || !document.isArray()) {
            return;
        }
        const auto array = document.array();
        std::vector<QList<int>> entries;
        entries.reserve(array.size());
        for (const auto &entry : array) {
            auto &ids = entries.emplace_back();
            for (const auto &id : entry.toArray()) {
                ids.append(id.toInt());
            }
        }
        received(std::move(entries));
    });
}

void ApiClient::getMediaAssetCounts(QObject &context, std::function<void(MediaAssetCounts)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/media-assets/counts")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument document;
        if (!readJson(reply, "Galerie-Anzahlen laden", document) || !document.isObject()) return;

        const auto response = document.object();
        const auto filters = response["filters"].toObject();
        const auto albums = response["albums"].toObject();
        MediaAssetCounts counts;
        for (const auto filter : {MediaAssetFilter::All, MediaAssetFilter::Favorites,
                 MediaAssetFilter::Unassigned, MediaAssetFilter::DanceVideos,
                 MediaAssetFilter::Artworks}) {
            counts.filters.insert(filter, filters.value(filterValue(filter)).toInteger());
        }
        for (auto it = albums.constBegin(); it != albums.constEnd(); ++it) {
            counts.albums.insert(it.key().toInt(), it.value().toInteger());
        }
        received(std::move(counts));
    });
}

void ApiClient::getArtwork(const int id, QObject &context,
                           std::function<void(std::optional<Artwork>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QString("/artworks/%1").arg(id))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument document;
        if (!readJson(reply, "Kunstwerk laden", document) || !document.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto fields = document.object();
        received(Artwork{
            fields["title"].toString(), fields["description"].toString(), fields["creation_date_text"].toString(),
            fields["location"].toString(), fields["collection"].toString(), fields["artwork_type"].toString(),
            fields["medium"].toString(), fields["source_url"].toString(), fields["image_rights"].toString()
        });
    });
}

void ApiClient::saveArtwork(const int id, const Artwork &artwork, const QString &localFile,
                            QObject &context, LoadFinished finished) {
    const auto optionalText = [](const QString &text) -> QJsonValue {
        return text.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
    };
    const QJsonObject fields{
        {"title", artwork.title}, {"description", optionalText(artwork.description)},
        {"creation_date_text", optionalText(artwork.creationDate)}, {"location", optionalText(artwork.location)},
        {"collection", optionalText(artwork.collection)}, {"artwork_type", optionalText(artwork.type)},
        {"medium", optionalText(artwork.medium)}, {"source_url", optionalText(artwork.sourceUrl)},
        {"image_rights", optionalText(artwork.imageRights)}
    };
    auto *multipart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart metadata;
    metadata.setRawHeader("Content-Disposition", "form-data; name=\"metadata\"");
    metadata.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    metadata.setBody(QJsonDocument(fields).toJson(QJsonDocument::Compact));
    multipart->append(metadata);
    if (!localFile.isEmpty()) {
        auto *file = new QFile(localFile, multipart);
        if (!file->open(QIODevice::ReadOnly)) {
            delete multipart;
            finished(false);
            return;
        }
        QHttpPart image;
        image.setRawHeader("Content-Disposition",
            "form-data; name=\"image\"; filename=\"" + QFileInfo(localFile).fileName().toUtf8() + '"');
        image.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        image.setBodyDevice(file);
        multipart->append(image);
    }
    QNetworkRequest request(buildUrl(id ? QString("/artworks/%1").arg(id) : QStringLiteral("/artworks")));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.sendCustomRequest(request, id ? "PUT" : "POST", multipart);
    multipart->setParent(reply);
    finishFileChange(reply, context, std::move(finished));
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

void ApiClient::importMediaAsset(const QString &localFile, const MediaAssetImport &metadata,
                                 QObject &context, LoadFinished finished) {
    QUrl url = buildUrl("/media-assets");
    QByteArray query = "filename=" + QUrl::toPercentEncoding(QFileInfo(localFile).fileName());
    if (metadata.icon) query.append("&system_album=icons");
    else if (metadata.albumId) query.append("&album_id=" + QByteArray::number(metadata.albumId));
    if (!metadata.title.isEmpty()) query.append("&title=" + QUrl::toPercentEncoding(metadata.title));
    if (!metadata.sourceUrl.isEmpty()) query.append("&source_url=" + QUrl::toPercentEncoding(metadata.sourceUrl));
    if (metadata.favorite) query.append("&is_favorite=true");
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);
    QNetworkRequest request(url);
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    uploadLocalFile(request, "POST", localFile, context, std::move(finished));
}

void ApiClient::getMediaThumbnail(const int id, QObject &context, std::function<void(const QPixmap &)> received) {
    QNetworkRequest request(buildUrl(assetPath(id) + "/thumbnail"));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QPixmap thumbnail;
        if (requestSucceeded(reply)) {
            thumbnail.loadFromData(reply->readAll(), "WEBP");
        }
        received(thumbnail);
    });
}

void ApiClient::renameMediaIcon(const int id, const QString &filename, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(assetPath(id) + "/filename"), "PATCH", {{"filename", filename}},
                   context, std::move(finished));
}

void ApiClient::setMediaAssetTitle(const int id, const QString &title, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(assetPath(id) + "/title"), "PATCH", {{"title", title}}, context, std::move(finished));
}

QUrl ApiClient::mediaAssetUrl(const int id) {
    return buildUrl(assetPath(id) + "/original");
}

void ApiClient::downloadMediaAsset(const int id, const QString &localFile, LoadFinished finished) {
    downloadLocalFile(mediaAssetUrl(id), localFile, std::move(finished));
}

void ApiClient::getMediaAssetBytes(const int id, QObject &context, std::function<void(QByteArray)> received) {
    QNetworkRequest request(mediaAssetUrl(id));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        received(requestSucceeded(reply) ? reply->readAll() : QByteArray());
    });
}

void ApiClient::assignMediaAssets(const QList<int> &ids, const int albumId, QObject &context, LoadFinished finished) {
    const QJsonValue album = albumId ? QJsonValue(albumId) : QJsonValue(QJsonValue::Null);
    sendFileChange(buildUrl("/media-assets/album"), "PUT", {{"ids", assetSelection(ids)}, {"album_id", album}},
                   context, std::move(finished));
}

void ApiClient::deleteMediaAssets(const QList<int> &ids, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl("/media-assets"), "DELETE", {{"ids", assetSelection(ids)}}, *this,
        [this, owner = QPointer<QObject>(&context), finished = std::move(finished)](const bool success) {
            if (success) emit mediaAssetsChanged();
            if (owner) finished(success);
        });
}

void ApiClient::saveMediaAlbum(const int id, const QString &name, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(id ? albumPath(id) : "/media-albums"), id ? "PATCH" : "POST", {{"name", name}},
                   context, std::move(finished));
}

void ApiClient::deleteMediaAlbum(const int id, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl(albumPath(id)), "DELETE", {}, context, std::move(finished));
}
