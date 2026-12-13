#include "ApiClient.h"

#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

void ApiClient::requestDecisionJournal(const QString &path, const QByteArray &method, const QJsonObject &body,
                                       QObject &context, DecisionJournalFinished finished) {
    requestPersonalEntry(QStringLiteral("/decisions") + path, method, body, context, std::move(finished));
}

void ApiClient::requestExperiment(const QString &path, const QByteArray &method, const QJsonObject &body,
                                  QObject &context, DecisionJournalFinished finished) {
    requestPersonalEntry(QStringLiteral("/experiments") + path, method, body, context, std::move(finished));
}

void ApiClient::requestSelfImage(const QString &path, const QByteArray &method, const QJsonObject &body,
                                 QObject &context, DecisionJournalFinished finished) {
    requestPersonalEntry(QStringLiteral("/self-image") + path, method, body, context, std::move(finished));
}

void ApiClient::requestPersonalEntry(const QString &path, const QByteArray &method, const QJsonObject &body,
                                     QObject &context, DecisionJournalFinished finished) {
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    QByteArray data;
    if (method == "POST" || method == "PUT") {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        data = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }
    auto *reply = manager.sendCustomRequest(request, method, data);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QJsonDocument response;
        const bool ok = status == 204 ? requestSucceeded(reply) : readJson(reply, {}, response);
        finished(ok, status, response);
    });
}
