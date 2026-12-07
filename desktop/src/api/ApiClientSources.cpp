#include "ApiClient.h"
#include "ApiJson.h"
#include "../ImportDirectory.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

static bool removeDocumentFile(const QString &file) {
    if (QFile::exists(file) && !QFile::remove(file)) {
        return false;
    }
    QDir().rmdir(QFileInfo(file).absolutePath());
    return true;
}

static std::vector<Source> parseSources(const QJsonArray &items) {
    std::vector<Source> sources;
    for (const QJsonValue &value : items) {
        const QJsonObject source = value.toObject();
        const QJsonValue categoryId = source["category_id"];
        sources.push_back({
            .id = source["id"].toInt(),
            .title = source["title"].toString(),
            .url = source["url"].toString(),
            .filePath = source["file_path"].toString(),
            .categoryId = categoryId.isDouble() ? std::optional{categoryId.toInt()} : std::nullopt,
            .favicon = ApiJson::toBytes(source["favicon"])
        });
    }
    return sources;
}

static QString nodeSourcesPath(const int nodeId) {
    return QString("/domain-nodes/%1/sources").arg(nodeId);
}

static QJsonObject sourceDetails(const QString &title, const std::optional<int> categoryId) {
    return {{"title", title},
            {"category_id", categoryId ? QJsonValue(*categoryId) : QJsonValue(QJsonValue::Null)}};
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

void ApiClient::linkNodeSource(const int nodeId, const int sourceId) {
    changeNodeSource(nodeId, sourceId, "PUT");
}

void ApiClient::unlinkNodeSource(const int nodeId, const int sourceId) {
    changeNodeSource(nodeId, sourceId, "DELETE");
}

void ApiClient::changeNodeSource(
    const int nodeId, const int sourceId, const QByteArray &method
) {
    const QNetworkRequest request(buildUrl(nodeSourcesPath(nodeId) + "/" + QString::number(sourceId)));
    auto *reply = manager.sendCustomRequest(request, method);
    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        if (requestSucceeded(reply)) {
            getNodeSources(nodeId);
        }
        reply->deleteLater();
    });
}

void ApiClient::createSource(const QString &url, const QString &title, const std::optional<int> categoryId) {
    auto body = sourceDetails(title, categoryId);
    body["url"] = url;
    sendChange(PATH_SOURCES, "POST", body, &ApiClient::sourcesChanged);
}

bool ApiClient::createDocumentSource(const QString &file, const QString &title,
                                     const std::optional<int> categoryId) {
    const auto directoryId = createImportDirectory(QDir(Source::documentFile("sources")));
    if (!directoryId) {
        return false;
    }
    const QString relativePath = QString("sources/%1/%2")
        .arg(*directoryId).arg(QFileInfo(file).fileName());
    const QString destination = Source::documentFile(relativePath);
    if (!QFile::copy(file, destination)) {
        QDir().rmdir(QFileInfo(destination).absolutePath());
        return false;
    }

    auto body = sourceDetails(title, categoryId);
    body["file_path"] = relativePath;
    sendChange(QString(PATH_SOURCES) + "/documents", "POST", body, &ApiClient::sourcesChanged,
        [destination](const bool success) {
            if (!success) {
                removeDocumentFile(destination);
            }
        });
    return true;
}

void ApiClient::updateSource(const int id, const QString &title, const std::optional<int> categoryId) {
    sendChange(
        QString("%1/%2").arg(PATH_SOURCES).arg(id), "PATCH",
        sourceDetails(title, categoryId), &ApiClient::sourcesChanged
    );
}

void ApiClient::getSourceCategories() {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_SOURCE_CATEGORIES)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Quellenkategorien laden", response) && response.isArray()) {
            std::vector<SourceCategory> categories;
            for (const auto &value : response.array()) {
                const auto category = value.toObject();
                categories.push_back({category["id"].toInt(), category["name"].toString()});
            }
            emit sourceCategoriesReceived(categories);
        }
        reply->deleteLater();
    });
}

void ApiClient::saveSourceCategory(const int id, const QString &name) {
    const QJsonObject body{{"name", name}};
    if (id == 0) {
        sendChange(PATH_SOURCE_CATEGORIES, "POST", body, &ApiClient::sourceCategoriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_SOURCE_CATEGORIES).arg(id), "PUT",
                   body, &ApiClient::sourceCategoriesChanged);
    }
}

void ApiClient::deleteSourceCategory(const int id) {
    sendChange(QString("%1/%2").arg(PATH_SOURCE_CATEGORIES).arg(id), "DELETE", {},
               &ApiClient::sourceCategoriesChanged, [this](const bool success) {
                   if (success) {
                       emit sourcesChanged();
                   }
               });
}

void ApiClient::deleteSource(const Source &source) {
    sendChange(
        QString("%1/%2").arg(PATH_SOURCES).arg(source.id), "DELETE", {}, &ApiClient::sourcesChanged,
        [this, filePath = source.filePath](const bool success) {
            if (success && !filePath.isEmpty() && !removeDocumentFile(Source::documentFile(filePath))) {
                emit requestFailed("Die lokale Dokumentkopie konnte nicht gelöscht werden.");
            }
        }
    );
}
