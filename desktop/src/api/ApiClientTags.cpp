#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

#include <utility>

namespace {
std::vector<int> parseTypeIds(const QJsonObject &item) {
    std::vector<int> ids;
    const auto values = item.value("entity_type_ids").toArray();
    for (const auto &id : values) {
        ids.push_back(id.toInt());
    }
    return ids;
}

QJsonArray typeIdsJson(const std::vector<int> &ids) {
    QJsonArray values;
    for (const int id : ids) {
        values.append(id);
    }
    return values;
}
}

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
        const auto groups = catalogJson.value("groups");
        if (!types.isArray() || !tags.isArray() || !groups.isArray()) {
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
            catalog.tags.push_back({
                .id = item.value("id").toInt(),
                .name = item.value("name").toString(),
                .parentId = item.value("parent_id").toInt(),
                .tagGroupId = item.value("tag_group_id").toInt(),
                .isSystem = item.value("is_system").toBool(),
                .entityTypeIds = parseTypeIds(item)
            });
        }
        const auto groupItems = groups.toArray();
        for (const auto &value : groupItems) {
            const auto item = value.toObject();
            catalog.groups.push_back({
                .id = item.value("id").toInt(),
                .name = item.value("name").toString(),
                .allowMultiple = item.value("allow_multiple").toBool(),
                .entityTypeIds = parseTypeIds(item)
            });
        }
        finished(std::move(catalog));
    });
}

void ApiClient::saveTag(const TagListItem &tag, QObject &context, LoadFinished finished) {
    const QJsonObject body{
        {"name", tag.name},
        {"parent_id", tag.parentId ? QJsonValue(tag.parentId) : QJsonValue(QJsonValue::Null)},
        {"tag_group_id", tag.tagGroupId ? QJsonValue(tag.tagGroupId) : QJsonValue(QJsonValue::Null)},
        {"entity_type_ids", typeIdsJson(tag.entityTypeIds)}
    };
    changeTagCatalogEntry("/tags", tag.id, tag.id ? "PUT" : "POST", body, context, std::move(finished));
}

void ApiClient::saveTagGroup(const TagGroupListItem &group, QObject &context, LoadFinished finished) {
    const QJsonObject body{
        {"name", group.name},
        {"allow_multiple", group.allowMultiple},
        {"entity_type_ids", typeIdsJson(group.entityTypeIds)}
    };
    changeTagCatalogEntry("/tag-groups", group.id, group.id ? "PUT" : "POST", body, context, std::move(finished));
}

void ApiClient::deleteTag(const int id, QObject &context, LoadFinished finished) {
    changeTagCatalogEntry("/tags", id, "DELETE", {}, context, std::move(finished));
}

void ApiClient::deleteTagGroup(const int id, QObject &context, LoadFinished finished) {
    changeTagCatalogEntry("/tag-groups", id, "DELETE", {}, context, std::move(finished));
}

void ApiClient::changeTagCatalogEntry(const QString &resource, const int id, const QByteArray &method,
                                      const QJsonObject &body, QObject &context, LoadFinished finished) {
    const auto path = id ? QStringLiteral("%1/%2").arg(resource).arg(id) : resource;
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    if (body.isEmpty()) {
        finishFileChange(manager.sendCustomRequest(request, method), context, std::move(finished));
    } else {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        finishFileChange(manager.sendCustomRequest(request, method, QJsonDocument(body).toJson()),
                         context, std::move(finished));
    }
}
