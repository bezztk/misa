#include "ApiClient.h"

#include <QFile>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSaveFile>

#include <utility>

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
