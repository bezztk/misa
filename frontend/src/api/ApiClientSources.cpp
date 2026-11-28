#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

static std::vector<Source> parseSources(const QJsonArray &items) {
    std::vector<Source> sources;
    for (const QJsonValue &value : items) {
        const QJsonObject source = value.toObject();
        sources.push_back({
            .id = source["id"].toString(),
            .title = source["title"].toString(),
            .url = source["url"].toString(),
            .resourceType = source["resource_type"].toString(),
            .description = source["description"].toString(),
            .resourceTypeId = source["resource_type_id"].toInt(),
            .favicon = ApiJson::toBytes(source["favicon"])
        });
    }
    return sources;
}

static QString nodeSourcesPath(const int nodeId) {
    return QString("/domain-nodes/%1/sources").arg(nodeId);
}

void ApiClient::getSources() {
    QNetworkReply *reply = manager.get(QNetworkRequest(buildUrl(PATH_SOURCES)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Quellen laden", response) && response.isArray()) {
            emit sourcesReceived(parseSources(response.array()));
        }
        reply->deleteLater();
    });
}

void ApiClient::getNodeSources(const int nodeId) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(nodeSourcesPath(nodeId))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        QJsonDocument response;
        if (readJson(reply, "Verknüpfte Quellen laden", response) && response.isArray()) {
            emit nodeSourcesReceived(nodeId, parseSources(response.array()));
        }
        reply->deleteLater();
    });
}

void ApiClient::linkNodeSource(const int nodeId, const QString &sourceId) {
    changeNodeSource(nodeId, sourceId, "PUT");
}

void ApiClient::unlinkNodeSource(const int nodeId, const QString &sourceId) {
    changeNodeSource(nodeId, sourceId, "DELETE");
}

void ApiClient::changeNodeSource(
    const int nodeId, const QString &sourceId, const QByteArray &method
) {
    const QNetworkRequest request(buildUrl(nodeSourcesPath(nodeId) + "/" + sourceId));
    auto *reply = manager.sendCustomRequest(request, method);
    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        if (requestSucceeded(reply)) {
            getNodeSources(nodeId);
        }
        reply->deleteLater();
    });
}

void ApiClient::createSource(const QString &url) {
    sendChange(PATH_SOURCES, "POST", {{"url", url}}, &ApiClient::sourcesChanged);
}

void ApiClient::updateSourceTitle(const QString &id, const QString &title) {
    sendChange(
        QString("%1/%2/title").arg(PATH_SOURCES, id), "PATCH",
        {{"title", title}}, &ApiClient::sourcesChanged
    );
}

void ApiClient::deleteSource(const QString &id) {
    sendChange(
        QString("%1/%2").arg(PATH_SOURCES, id), "DELETE", {}, &ApiClient::sourcesChanged
    );
}
