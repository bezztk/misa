#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>


void ApiClient::getRssFeeds(LoadFinished finished) {
    auto *reply = getData(PATH_RSS_FEEDS, finished);
    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "RSS-Abonnements laden", response) || !response.isArray()) {
            reply->deleteLater();
            if (finished) finished(false);
            return;
        }

        std::vector<RssFeed> feeds;
        const QJsonArray feedItems = response.array();
        for (const QJsonValue &value : feedItems) {
            const QJsonObject object = value.toObject();
            RssFeed feed{
                .id = object["id"].toInt(),
                .url = object["url"].toString(),
                .title = object["title"].toString(),
                .titleIsCustom = object["title_is_custom"].toBool(),
                .enabled = object["enabled"].toBool(),
                .isHidden = object["is_hidden"].toBool(),
                .favicon = ApiJson::toBytes(object["favicon"])
            };
            if (!object["last_fetched_at"].isNull()) {
                feed.lastFetchedAt = QDateTime::fromString(
                    object["last_fetched_at"].toString(), Qt::ISODate
                );
            }
            feeds.push_back(std::move(feed));
        }
        emit rssFeedsReceived(feeds);
        reply->deleteLater();
        if (finished) finished(true);
    });
}

void ApiClient::createRssFeed(const QString &url) {
    QNetworkRequest request(buildUrl(PATH_RSS_FEEDS));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.post(
        request,
        QJsonDocument(QJsonObject{{"url", url}}).toJson()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit rssFeedCreated();
        }
        reply->deleteLater();
    });
}

void ApiClient::updateRssFeed(const int id, const QString &title) {
    QNetworkRequest request(buildUrl(
        PATH_RSS_FEEDS + QString("/") + QString::number(id)
    ));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.sendCustomRequest(
        request,
        "PATCH",
        QJsonDocument(QJsonObject{{"title", title}}).toJson()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit rssFeedUpdated();
        }
        reply->deleteLater();
    });
}


void ApiClient::refreshRssFeed(const int id) {
    QNetworkReply *reply = manager.post(
        QNetworkRequest(buildUrl(
            PATH_RSS_FEEDS + QString("/") + QString::number(id) + "/refresh"
        )),
        QByteArray()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit rssFeedsRefreshed();
        }
        reply->deleteLater();
    });
}

void ApiClient::refreshAllRssFeeds(LoadFinished finished) {
    QNetworkRequest request(buildUrl(PATH_RSS_FEEDS + QString("/refresh")));
    request.setAttribute(HANDLE_ERROR_LOCALLY, static_cast<bool>(finished));
    auto *reply = manager.post(request, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        const bool successful = requestSucceeded(reply);
        reply->deleteLater();
        if (finished) {
            finished(successful);
        } else if (successful) {
            emit rssFeedsRefreshed();
        }
    });
}

void ApiClient::markRssFeedRead(const int id) {
    QNetworkReply *reply = manager.post(
        QNetworkRequest(buildUrl(
            PATH_RSS_FEEDS + QString("/") + QString::number(id) + "/read"
        )),
        QByteArray()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit rssFeedEntriesRead();
        }
        reply->deleteLater();
    });
}

void ApiClient::deleteRssFeed(const int id) {
    QNetworkReply *reply = manager.deleteResource(QNetworkRequest(buildUrl(
        PATH_RSS_FEEDS + QString("/") + QString::number(id)
    )));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit rssFeedDeleted();
        }
        reply->deleteLater();
    });
}


void ApiClient::getRssEntries(LoadFinished finished) {
    auto *reply = getData(PATH_RSS_ENTRIES, finished);
    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "RSS-Einträge laden", response) || !response.isArray()) {
            reply->deleteLater();
            if (finished) finished(false);
            return;
        }

        std::vector<RssEntry> entries;
        const QJsonArray entryItems = response.array();
        for (const QJsonValue &value : entryItems) {
            const QJsonObject object = value.toObject();
            RssEntry entry{
                .id = object["id"].toInt(),
                .feedId = object["feed_id"].toInt(),
                .feedTitle = object["feed_title"].toString(),
                .feedTitleIsCustom = object["feed_title_is_custom"].toBool(),
                .externalId = object["external_id"].toString(),
                .title = object["title"].toString(),
                .url = object["url"].toString(),
                .summary = object["summary"].toString(),
                .isRead = object["is_read"].toBool(),
                .isBookmarked = object["is_bookmarked"].toBool()
            };
            if (!object["published_at"].isNull()) {
                entry.publishedAt = QDateTime::fromString(
                    object["published_at"].toString(), Qt::ISODate
                );
            }
            entries.push_back(std::move(entry));
        }
        emit rssEntriesReceived(entries);
        reply->deleteLater();
        if (finished) finished(true);
    });
}

void ApiClient::updateRssEntryRead(const int id, const bool isRead) {
    sendChange(PATH_RSS_ENTRIES + QString("/") + QString::number(id),
               "PATCH", {{"is_read", isRead}}, &ApiClient::rssEntryUpdated);
}

void ApiClient::updateRssEntryBookmark(const int id, const bool isBookmarked) {
    sendChange(PATH_RSS_ENTRIES + QString("/") + QString::number(id),
               "PATCH", {{"is_bookmarked", isBookmarked}}, &ApiClient::rssEntryUpdated);
}
