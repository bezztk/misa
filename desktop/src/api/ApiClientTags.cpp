#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

void ApiClient::getTagCatalog(QObject &context, std::function<void(std::optional<TagCatalog>)> finished) {
    auto *reply = getData("/tags", true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Tags laden", response) || !response.isObject()) {
            finished(std::nullopt);
            return;
        }

        const auto catalogJson = response.object();
        const auto types = catalogJson.value("entity_types");
        const auto tags = catalogJson.value("tags");
        if (!types.isArray() || !tags.isArray()) {
            finished(std::nullopt);
            return;
        }

        TagCatalog catalog;
        const auto typeItems = types.toArray();
        for (const auto &value : typeItems) {
            const auto type = value.toObject();
            catalog.entityTypes.push_back({type.value("id").toInt(), type.value("name").toString()});
        }
        const auto tagItems = tags.toArray();
        for (const auto &value : tagItems) {
            const auto item = value.toObject();
            TagListItem tag{
                .id = item.value("id").toInt(),
                .name = item.value("name").toString(),
                .parentId = item.value("parent_id").toInt(),
                .tagGroupId = item.value("tag_group_id").toInt(),
                .entityTypeIds = {}
            };
            const auto entityTypeIds = item.value("entity_type_ids").toArray();
            for (const auto &id : entityTypeIds) {
                tag.entityTypeIds.push_back(id.toInt());
            }
            catalog.tags.push_back(std::move(tag));
        }
        finished(std::move(catalog));
    });
}

void ApiClient::saveTag(const TagListItem &tag, QObject &context, LoadFinished finished) {
    const auto path = tag.id ? QStringLiteral("/tags/%1").arg(tag.id) : QStringLiteral("/tags");
    QJsonArray entityTypeIds;
    for (const int id : tag.entityTypeIds) {
        entityTypeIds.append(id);
    }
    const QJsonObject body{
        {"name", tag.name},
        {"parent_id", tag.parentId ? QJsonValue(tag.parentId) : QJsonValue(QJsonValue::Null)},
        {"entity_type_ids", entityTypeIds}
    };
    QNetworkRequest request(buildUrl(path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    finishFileChange(manager.sendCustomRequest(request, tag.id ? "PUT" : "POST", QJsonDocument(body).toJson()),
                     context, std::move(finished));
}
