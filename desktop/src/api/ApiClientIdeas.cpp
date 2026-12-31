#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>

void ApiClient::getIdeas(LoadFinished finished) {
    auto *reply = getData(PATH_IDEAS, finished);

    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Ideen laden", response) || !response.isArray()) {
            if (!finished && !response.isNull() && !response.isArray()) {
                emit requestFailed("Ideen laden: Unerwartetes Datenformat");
            }
            reply->deleteLater();
            if (finished) finished(false);
            return;
        }

        std::vector<Idea> ideas;
        const QJsonArray ideaItems = response.array();
        for (const QJsonValue &value : ideaItems) {
            const QJsonObject object = value.toObject();
            Idea idea{
                .id = object["id"].toInt(),
                .title = object["title"].toString(),
                .content = object["content"].toString(),
                .phaseId = object["phase_id"].toInt(),
                .stateId = object["state_id"].toInt(),
                .createdAt = QDateTime::fromString(
                    object["created_at"].toString(), Qt::ISODate
                ),
                .comments = parseComments(object["comments"].toArray()),
                .tags = ApiJson::toAssignedTags(object["tags"])
            };
            if (const QJsonValue contextId = object["context_id"]; !contextId.isNull()) {
                idea.contextId = contextId.toInt();
            }
            if (!object["completed_at"].isNull()) {
                idea.completedAt = QDateTime::fromString(
                    object["completed_at"].toString(), Qt::ISODate
                );
            }
            ideas.push_back(std::move(idea));
        }

        emit ideasReceived(ideas);
        reply->deleteLater();
        if (finished) finished(true);
    });
}

void ApiClient::createIdea(const CreateIdea &idea) {
    QNetworkRequest request(buildUrl(PATH_IDEAS));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.post(
        request,
        QJsonDocument(QJsonObject{
            {"title", idea.title},
            {"content", idea.content}
        }).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit ideaCreated();
        }
        reply->deleteLater();
    });
}

void ApiClient::updateIdeaField(
    const int id,
    const IdeaField field,
    const QJsonValue &value
) {
    QNetworkRequest request(buildUrl(
        "/ideas/" + QString::number(id)
        + "/fields/" + QString::number(static_cast<int>(field))
    ));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.sendCustomRequest(
        request,
        "PATCH",
        QJsonDocument(QJsonObject{{"value", value}}).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit ideaUpdated();
        }
        reply->deleteLater();
    });
}

void ApiClient::updateIdeaContext(const int id, const std::optional<int> contextId,
                                const std::vector<int> &goalIds) {
    sendChange(
        QString("%1/%2/context").arg(PATH_IDEAS).arg(id), "PUT",
        {{"context_id", contextId ? QJsonValue(*contextId) : QJsonValue(QJsonValue::Null)},
         {"goal_ids", ApiJson::fromIds(goalIds)}},
        &ApiClient::ideaUpdated, [this](const bool success) {
            if (success) {
                emit goalsChanged();
            }
        }
    );
}

void ApiClient::deleteIdea(const int id) {
    QNetworkReply *reply = manager.deleteResource(QNetworkRequest(buildUrl(
        "/ideas/" + QString::number(id)
    )));

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit ideaDeleted();
        }
        reply->deleteLater();
    });
}
