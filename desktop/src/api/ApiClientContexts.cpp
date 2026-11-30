#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

static QJsonObject contextJson(const QString &title, const QByteArray &icon, const QColor &color) {
    return {
        {"title", title},
        {"icon", icon.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(ApiJson::fromBytes(icon))},
        {"color", color.isValid() ? QJsonValue(color.name()) : QJsonValue(QJsonValue::Null)}
    };
}

static std::vector<Goal> parseGoals(const QJsonArray &items) {
    std::vector<Goal> goals;
    for (const QJsonValue &value : items) {
        const QJsonObject object = value.toObject();
        Goal goal{
            .entityId = object["entity_id"].toInt(),
            .contextId = object["context_id"].toInt(),
            .name = object["name"].toString(),
            .description = object["description"].toString(),
            .deadline = QDate::fromString(object["deadline"].toString(), Qt::ISODate),
            .completedAt = QDateTime::fromString(object["completed_at"].toString(), Qt::ISODate)
        };
        const QJsonArray entityIds = object["entity_ids"].toArray();
        for (const QJsonValue &entityId : entityIds) {
            goal.entityIds.push_back(entityId.toInt());
        }
        goals.push_back(std::move(goal));
    }
    return goals;
}

static QJsonObject goalJson(const QString &name, const QString &description, const QDate &deadline) {
    return {
        {"name", name},
        {"description", description.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(description)},
        {"deadline", deadline.isValid() ? QJsonValue(deadline.toString(Qt::ISODate)) : QJsonValue(QJsonValue::Null)}
    };
}

const std::vector<Context> &ApiClient::contexts() const {
    return loadedContexts;
}

void ApiClient::getContexts(LoadFinished finished) {
    auto *reply = getData(PATH_CONTEXTS, finished);
    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        const bool loaded = readJson(reply, "Kontexte laden", response) && response.isArray();
        if (loaded) {
            std::vector<Context> contexts;
            const QJsonArray contextItems = response.array();
            for (const QJsonValue &value : contextItems) {
                const QJsonObject context = value.toObject();
                contexts.push_back({
                    .id = context["id"].toInt(),
                    .title = context["title"].toString(),
                    .icon = ApiJson::toBytes(context["icon"]),
                    .color = QColor(context["color"].toString()),
                    .entityCount = context["entity_count"].toInteger(),
                    .goals = parseGoals(context["goals"].toArray())
                });
            }
            loadedContexts = std::move(contexts);
            emit contextsReceived(loadedContexts);
        }
        reply->deleteLater();
        if (finished) finished(loaded);
    });
}

void ApiClient::createContext(const QString &title, const QByteArray &icon, const QColor &color) {
    sendChange(PATH_CONTEXTS, "POST", contextJson(title, icon, color), &ApiClient::contextsChanged);
}

void ApiClient::updateContext(
    const int id,
    const QString &title,
    const QByteArray &icon,
    const QColor &color
) {
    sendChange(
        QString("%1/%2").arg(PATH_CONTEXTS).arg(id), "PUT", contextJson(title, icon, color),
        &ApiClient::contextsChanged
    );
}

void ApiClient::deleteContext(const int id) {
    sendChange(
        QString("%1/%2").arg(PATH_CONTEXTS).arg(id), "DELETE", {}, &ApiClient::contextsChanged
    );
}

void ApiClient::createGoal(
    const int contextId, const QString &name, const QString &description, const QDate &deadline
) {
    sendChange(
        QString("%1/%2/goals").arg(PATH_CONTEXTS).arg(contextId), "POST",
        goalJson(name, description, deadline), &ApiClient::goalsChanged
    );
}

void ApiClient::updateGoal(
    const int id, const QString &name, const QString &description, const QDate &deadline
) {
    sendChange(QString("/goals/%1").arg(id), "PUT", goalJson(name, description, deadline), &ApiClient::goalsChanged);
}

void ApiClient::setGoalCompleted(const int id, const bool completed) {
    sendChange(QString("/goals/%1/completion").arg(id), "PUT", {{"completed", completed}}, &ApiClient::goalsChanged);
}

void ApiClient::setGoalEntityLinked(const int goalId, const int entityId, const bool linked) {
    sendChange(QString("/goals/%1/entities/%2").arg(goalId).arg(entityId), linked ? "PUT" : "DELETE", {},
        &ApiClient::goalsChanged);
}
