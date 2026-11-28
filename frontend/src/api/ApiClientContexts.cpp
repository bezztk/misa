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
                    .entityCount = context["entity_count"].toInteger()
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
