#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>

#include <utility>

namespace {
std::vector<int> parseIds(const QJsonArray &values) {
    std::vector<int> ids;
    for (const auto &id : values) {
        ids.push_back(id.toInt());
    }
    return ids;
}

QJsonArray idsJson(const std::vector<int> &ids) {
    QJsonArray values;
    for (const int id : ids) {
        values.append(id);
    }
    return values;
}

std::vector<TagListItem> parseTags(const QJsonArray &items) {
    std::vector<TagListItem> tags;
    for (const auto &value : items) {
        const auto item = value.toObject();
        tags.push_back({
            .id = item.value("id").toInt(),
            .name = item.value("name").toString(),
            .parentId = item.value("parent_id").toInt(),
            .tagGroupId = item.value("tag_group_id").toInt(),
            .isSystem = item.value("is_system").toBool(),
            .systemKey = item.value("system_key").toString(),
            .effectiveGroupId = item.value("effective_group_id").toInt(),
            .entityTypeIds = parseIds(item.value("entity_type_ids").toArray()),
            .isGlobal = item.value("is_global").toBool()
        });
    }
    return tags;
}

std::vector<TagGroupListItem> parseGroups(const QJsonArray &items) {
    std::vector<TagGroupListItem> groups;
    for (const auto &value : items) {
        const auto item = value.toObject();
        groups.push_back({
            .id = item.value("id").toInt(),
            .name = item.value("name").toString(),
            .allowMultiple = item.value("allow_multiple").toBool(),
            .entityTypeIds = parseIds(item.value("entity_type_ids").toArray()),
            .isGlobal = item.value("is_global").toBool()
        });
    }
    return groups;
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
        catalog.tags = parseTags(tags.toArray());
        catalog.groups = parseGroups(groups.toArray());
        finished(std::move(catalog));
    });
}

void ApiClient::getTagReferences(const int id, const bool group, QObject &context,
                                 std::function<void(std::optional<std::vector<TagReference>>)> finished) {
    const auto path = group ? QStringLiteral("/tag-groups/%1/references") : QStringLiteral("/tags/%1/references");
    auto *reply = getData(path.arg(id), true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Tag-Zuordnungen laden", response) || !response.isArray()) {
            finished(std::nullopt);
            return;
        }

        const auto items = response.array();
        std::vector<TagReference> references;
        references.reserve(items.size());
        for (const auto &value : items) {
            const auto item = value.toObject();
            references.push_back({
                .tagId = item.value("tag_id").toInt(),
                .entityId = item.value("entity_id").toInt(),
                .entityTypeId = item.value("entity_type_id").toInt(),
                .name = item.value("name").toString()
            });
        }
        finished(std::move(references));
    });
}

void ApiClient::getEntityTagOptions(const int entityId, QObject &context,
                                   std::function<void(std::optional<EntityTagOptions>)> finished) {
    auto *reply = getData(QStringLiteral("/entities/%1/tags").arg(entityId), true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Tags laden", response) || !response.isObject()) {
            finished(std::nullopt);
            return;
        }
        const auto object = response.object();
        finished(EntityTagOptions{
            .entityTypeId = object.value("entity_type_id").toInt(),
            .tags = parseTags(object.value("tags").toArray()),
            .groups = parseGroups(object.value("groups").toArray()),
            .assignedTagIds = parseIds(object.value("assigned_tag_ids").toArray())
        });
    });
}

void ApiClient::changeEntityTags(const int entityId, const int entityTypeId, const std::vector<int> &added,
                                 const std::vector<int> &removed, QObject &context, LoadFinished finished) {
    const QJsonObject body{
        {"add_tag_ids", idsJson(added)},
        {"remove_tag_ids", idsJson(removed)}
    };
    sendTagChange(QStringLiteral("/entities/%1/tags").arg(entityId), 0, "PATCH", body, *this,
                  [this, entityId, entityTypeId, receiver = QPointer(&context), finished = std::move(finished)](bool saved) {
        if (saved) {
            emit entityTagsChanged(entityId, entityTypeId);
        }
        if (receiver) {
            finished(saved);
        }
    });
}

void ApiClient::saveTag(const TagListItem &tag, QObject &context, LoadFinished finished) {
    const QJsonObject body{
        {"name", tag.name},
        {"parent_id", tag.parentId ? QJsonValue(tag.parentId) : QJsonValue(QJsonValue::Null)},
        {"tag_group_id", tag.tagGroupId ? QJsonValue(tag.tagGroupId) : QJsonValue(QJsonValue::Null)},
        {"entity_type_ids", idsJson(tag.entityTypeIds)}
    };
    changeTagCatalogEntry("/tags", tag.id, tag.id ? "PUT" : "POST", body, context, std::move(finished));
}

void ApiClient::setSystemTagTypes(const int id, const std::vector<int> &entityTypeIds,
                                  QObject &context, LoadFinished finished) {
    const QJsonObject body{{"entity_type_ids", idsJson(entityTypeIds)}};
    changeTagCatalogEntry(QStringLiteral("/tags/%1/entity-types").arg(id), 0, "PUT", body, *this,
                          [this, receiver = QPointer(&context), finished = std::move(finished)](const bool saved) {
        if (saved) {
            emit systemTagTypesChanged();
        }
        if (receiver) {
            finished(saved);
        }
    });
}

void ApiClient::saveTagGroup(const TagGroupListItem &group, QObject &context, LoadFinished finished) {
    const QJsonObject body{
        {"name", group.name},
        {"allow_multiple", group.allowMultiple},
        {"entity_type_ids", idsJson(group.entityTypeIds)}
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
    sendTagChange(resource, id, method, body, *this,
                  [this, receiver = QPointer(&context), finished = std::move(finished)](const bool saved) {
        if (saved) {
            emit tagCatalogChanged();
        }
        if (receiver) {
            finished(saved);
        }
    });
}

void ApiClient::sendTagChange(const QString &resource, const int id, const QByteArray &method,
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
