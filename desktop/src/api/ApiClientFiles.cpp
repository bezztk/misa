#include "ApiClient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>

#include <utility>

namespace {
QJsonObject locationJson(const FileLocation &location) {
    return {{"root", location.root}, {"path", location.path}};
}
}

QUrl ApiClient::fileUrl(const QString &path, const FileLocation &location) {
    QUrl url = buildUrl(path);
    url.setQuery(QString::fromLatin1("root=" + QUrl::toPercentEncoding(location.root)
        + "&path=" + QUrl::toPercentEncoding(location.path)), QUrl::StrictMode);
    return url;
}

void ApiClient::getFileRoots(QObject &context, std::function<void(std::vector<FileRoot>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/files/roots")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Dateibereiche laden", response) || !response.isArray()) {
            return;
        }
        std::vector<FileRoot> roots;
        for (const auto &value : response.array()) {
            const auto root = value.toObject();
            roots.push_back({root["id"].toString(), root["name"].toString(), root["writable"].toBool()});
        }
        received(std::move(roots));
    });
}

void ApiClient::getFileEntries(const FileLocation &location, QObject &context,
                               std::function<void(std::vector<FileEntry>)> received) {
    auto *reply = manager.get(QNetworkRequest(fileUrl("/files/entries", location)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Ordner laden", response) || !response.isArray()) {
            return;
        }
        std::vector<FileEntry> entries;
        for (const auto &value : response.array()) {
            const auto entry = value.toObject();
            entries.push_back({entry["name"].toString(), entry["directory"].toBool(),
                entry["size"].toInteger(), QDateTime::fromString(entry["modified_at"].toString(), Qt::ISODate)});
        }
        received(std::move(entries));
    });
}

void ApiClient::createFile(const FileLocation &location, const bool directory,
                           QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl("/files/entry"), "POST",
        {{"location", locationJson(location)}, {"directory", directory}}, context, std::move(finished));
}

void ApiClient::renameFile(const FileLocation &location, const QString &name,
                           QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl("/files/entry"), "PATCH",
        {{"location", locationJson(location)}, {"name", name}}, context, std::move(finished));
}

void ApiClient::deleteFile(const FileLocation &location, QObject &context, LoadFinished finished) {
    sendFileChange(fileUrl("/files/entry", location), "DELETE", {}, context, std::move(finished));
}

void ApiClient::transferFile(const FileLocation &source, const FileLocation &destination,
                             const bool moving, QObject &context, LoadFinished finished) {
    sendFileChange(buildUrl("/files/transfer"), "POST",
        {{"source", locationJson(source)}, {"destination", locationJson(destination)}, {"moving", moving}},
        context, std::move(finished));
}

void ApiClient::sendFileChange(const QUrl &url, const QByteArray &method, const QJsonObject &body,
                               QObject &context, LoadFinished finished) {
    QNetworkRequest request(url);
    QByteArray data;
    if (!body.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        data = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }
    finishFileChange(manager.sendCustomRequest(request, method, data), context, std::move(finished));
}

void ApiClient::finishFileChange(QNetworkReply *reply, QObject &context, LoadFinished finished) {
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        finished(requestSucceeded(reply));
    });
}

void ApiClient::uploadFile(const FileLocation &location, const QString &localFile,
                           QObject &context, LoadFinished finished) {
    uploadLocalFile(QNetworkRequest(fileUrl("/files/content", location)), "PUT",
                    localFile, context, std::move(finished));
}

void ApiClient::uploadLocalFile(QNetworkRequest request, const QByteArray &method, const QString &localFile,
                                QObject &context, LoadFinished finished) {
    auto *file = new QFile(localFile);
    if (!file->open(QIODevice::ReadOnly)) {
        const QString error = file->errorString();
        delete file;
        finished(false);
        emit requestFailed("Datei lesen: " + error);
        return;
    }
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
    request.setHeader(QNetworkRequest::ContentLengthHeader, file->size());
    request.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
    auto *reply = manager.sendCustomRequest(request, method, file);
    file->setParent(reply);
    finishFileChange(reply, context, std::move(finished));
}

void ApiClient::downloadFile(const FileLocation &location, const QString &localFile) {
    downloadLocalFile(fileUrl("/files/content", location), localFile);
}

void ApiClient::downloadLocalFile(const QUrl &url, const QString &localFile, LoadFinished finished) {
    auto *file = new QSaveFile(localFile);
    if (!file->open(QIODevice::WriteOnly)) {
        const QString error = file->errorString();
        delete file;
        if (finished) finished(false);
        emit requestFailed("Download speichern: " + error);
        return;
    }
    auto *reply = manager.get(QNetworkRequest(url));
    file->setParent(reply);
    reply->setReadBufferSize(64 * 1024);
    const auto write = [reply, file] {
        const QByteArray data = reply->readAll();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200) {
            file->write(data);
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, write);
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, write, finished = std::move(finished)] {
        write();
        const bool received = requestSucceeded(reply);
        const bool saved = received && file->commit();
        if (finished) finished(saved);
        if (received && !saved) {
            emit requestFailed("Download speichern: " + file->errorString());
        }
        reply->deleteLater();
    });
}
