#include "ApiClient.h"
#include "ApiJson.h"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonParseError>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimeZone>

#include <utility>

ApiClient::ApiClient(QObject *parent) : QObject(parent) {
    connect(&manager, &QNetworkAccessManager::finished, this,
            [this](QNetworkReply *reply) {
                if (requestSucceeded(reply)
                    || reply->request().attribute(HANDLE_ERROR_LOCALLY).toBool()) {
                    return;
                }

                const int status = reply->attribute(
                    QNetworkRequest::HttpStatusCodeAttribute
                ).toInt();
                const QString detail = status > 0
                    ? QString("HTTP %1").arg(status)
                    : reply->errorString();
                emit requestFailed(
                    QString("%1: %2").arg(reply->request().url().path(), detail)
                );
            });
}

const Metadata &ApiClient::metadata() const {
    return loadedMetadata;
}

QNetworkReply *ApiClient::transcribeSpeech(
    const QByteArray &audio, QObject &context,
    std::function<void(const QString &text, const QString &error)> finished
) {
    QNetworkRequest request(buildUrl("/speech/transcribe"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "audio/wav");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.post(request, audio);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        const auto response = QJsonDocument::fromJson(reply->readAll()).object();
        if (requestSucceeded(reply)) {
            const auto text = response.value("text");
            if (text.isString()) {
                finished(text.toString(), {});
                return;
            }
        }
        const auto error = response.value("error").toString();
        finished({}, error.isEmpty() ? QStringLiteral("Die Spracherkennung konnte nicht abgeschlossen werden.") : error);
    });
    return reply;
}

bool ApiClient::requestSucceeded(const QNetworkReply *reply) const {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
}

bool ApiClient::readJson(
    QNetworkReply *reply,
    const QString &operation,
    QJsonDocument &document
) {
    if (!requestSucceeded(reply)) {
        return false;
    }

    QJsonParseError error;
    document = QJsonDocument::fromJson(reply->readAll(), &error);
    if (error.error == QJsonParseError::NoError && !document.isNull()) {
        return true;
    }

    if (!reply->request().attribute(HANDLE_ERROR_LOCALLY).toBool()) {
        emit requestFailed(operation + ": Ungültige Serverantwort");
    }
    return false;
}

void ApiClient::sendChange(
    const QString &path,
    const QByteArray &method,
    const QJsonObject &body,
    void (ApiClient::*changed)(),
    std::function<void(bool)> finished
) {
    QNetworkRequest request(buildUrl(path));
    QByteArray data;
    if (!body.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        data = QJsonDocument(body).toJson();
    }
    auto *reply = manager.sendCustomRequest(request, method, data);
    connect(reply, &QNetworkReply::finished, this, [this, reply, changed, finished = std::move(finished)] {
        const bool success = requestSucceeded(reply);
        if (finished) {
            finished(success);
        }
        if (success && changed) {
            emit (this->*changed)();
        }
        reply->deleteLater();
    });
}

void ApiClient::getEntityComments(const int entityId, QObject &context,
                                  std::function<void(std::vector<Comment>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QStringLiteral("/entities/%1/comments").arg(entityId))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Kommentare laden", response) && response.isArray()) {
            received(parseComments(response.array()));
        }
    });
}

QNetworkReply *ApiClient::createComment(const int entityId, const QString &content) {
    QNetworkRequest request(buildUrl(
        "/entities/" + QString::number(entityId) + "/comments"
    ));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.post(
        request,
        QJsonDocument(QJsonObject{{"content", content}}).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply, entityId] {
        QJsonDocument response;
        if (readJson(reply, "Kommentar erstellen", response) && response.isObject()) {
            emit commentCreated(entityId, parseComment(response.object()));
        }
        reply->deleteLater();
    });
    return reply;
}

QNetworkReply *ApiClient::updateComment(const int id, const QString &content) {
    QNetworkRequest request(buildUrl("/comments/" + QString::number(id)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = manager.sendCustomRequest(
        request,
        "PATCH",
        QJsonDocument(QJsonObject{{"content", content}}).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Kommentar aktualisieren", response) && response.isObject()) {
            emit commentUpdated(parseComment(response.object()));
        }
        reply->deleteLater();
    });
    return reply;
}

void ApiClient::deleteComment(const int id) {
    const QNetworkRequest request(buildUrl("/comments/" + QString::number(id)));
    QNetworkReply *reply = manager.deleteResource(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        if (requestSucceeded(reply)) {
            emit commentDeleted(id);
        }
        reply->deleteLater();
    });
}

static MetadataItem parseMetadataItem(const QJsonValue &value) {
    const QJsonObject object = value.toObject();
    MetadataItem item{
        .id = object["id"].toInt(),
        .name = object["name"].toString()
    };

    if (!object["display_name"].isNull()) {
        item.displayName = object["display_name"].toString();
    }
    if (!object["description"].isNull()) {
        item.description = object["description"].toString();
    }
    if (!object["color"].isNull()) {
        item.color = object["color"].toString();
    }
    item.icon = ApiJson::toIconAppearance(object);

    return item;
}

static std::vector<MetadataItem> parseMetadataItems(const QJsonArray &array) {
    std::vector<MetadataItem> items;

    for (const QJsonValue &value : array) {
        items.push_back(parseMetadataItem(value));
    }

    return items;
}

static PursuitGoals parsePursuitGoals(const QJsonObject &object) {
    const auto id = [&object](const QString &field) -> std::optional<int> {
        const QJsonValue value = object[field];
        return value.isDouble() ? std::optional(value.toInt()) : std::nullopt;
    };
    return {
        .knowledgeLevelId = id("knowledge_level_id"),
        .completenessLevelId = id("completeness_level_id"),
        .flashcardStatusId = id("flashcard_status_id"),
        .verificationStatusId = id("verification_status_id"),
        .verificationLevelId = id("verification_level_id")
    };
}

static DomainNode parseDomainNode(const QJsonObject &object) {
    DomainNode node{
        .id = object["id"].toInt(),
        .name = object["name"].toString(),
        .hasDocument = object["has_document"].toBool(),
        .flashcardCount = object["flashcard_count"].toInt(),
        .taskCount = object["task_count"].toInt(),
        .pursuit = parsePursuitGoals(object["pursuit"].toObject())
    };
    node.comments = parseComments(object["comments"].toArray());

    if (const QJsonValue domainId = object["domain_id"]; domainId.isDouble()) {
        node.domainId = domainId.toInt();
    }
    if (!object["parent_id"].isNull()) {
        node.parentId = object["parent_id"].toInt();
    }
    if (const QJsonValue contextId = object["context_id"]; contextId.isDouble()) {
        node.contextId = contextId.toInt();
    }
    if (!object["knowledge_level_id"].isNull()) {
        node.knowledgeLevelId = object["knowledge_level_id"].toInt();
    }
    if (!object["completeness_level_id"].isNull()) {
        node.completenessLevelId = object["completeness_level_id"].toInt();
    }
    if (!object["flashcard_status_id"].isNull()) {
        node.flashcardStatusId = object["flashcard_status_id"].toInt();
    }
    if (!object["verification_status_id"].isNull()) {
        node.verificationStatusId = object["verification_status_id"].toInt();
    }
    if (!object["verification_level_id"].isNull()) {
        node.verificationLevelId = object["verification_level_id"].toInt();
    }

    return node;
}

void ApiClient::getNodeFlashcards(const int nodeId) {
    const quint64 sequence = ++nodeFlashcardLoadSequence;
    nodeFlashcardLoads.insert(nodeId, sequence);
    requestFlashcards(QString("/domain-nodes/%1/flashcards").arg(nodeId), *this,
                      [this, nodeId, sequence](const std::vector<Flashcard> &flashcards) {
                          if (nodeFlashcardLoads.value(nodeId) != sequence) return;
                          nodeFlashcardLoads.remove(nodeId);
                          emit nodeFlashcardsReceived(nodeId, flashcards);
                      });
}

void ApiClient::getAllFlashcards(QObject &context, std::function<void(std::vector<Flashcard>)> received) {
    requestFlashcards("/flashcards", context, std::move(received));
}

void ApiClient::requestFlashcards(
    const QString &path, QObject &context, std::function<void(std::vector<Flashcard>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(path)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Lernkarten laden", response) || !response.isArray()) {
            if (!response.isNull() && !response.isArray()) {
                emit requestFailed("Lernkarten laden: Unerwartetes Datenformat");
            }
            return;
        }

        std::vector<Flashcard> flashcards;
        const QJsonArray flashcardItems = response.array();
        for (const QJsonValue &value : flashcardItems) {
            const QJsonObject object = value.toObject();
            const QJsonValue nodeId = object["domain_node_id"];
            flashcards.push_back({
                .id = object["id"].toInt(),
                .front = object["front"].toString(),
                .back = object["back"].toString(),
                .retentionClassId = object["retention_class_id"].toInt(),
                .comments = parseComments(object["comments"].toArray()),
                .domainNodeId = nodeId.isDouble() ? std::optional(nodeId.toInt()) : std::nullopt,
                .documentName = object["document_name"].toString()
            });
        }
        received(std::move(flashcards));
    });
}

void ApiClient::notifyFlashcardsChanged(const std::optional<int> nodeId, const std::optional<int> otherNodeId) {
    if (nodeId) emit nodeFlashcardsChanged(*nodeId);
    if (otherNodeId && otherNodeId != nodeId) emit nodeFlashcardsChanged(*otherNodeId);
    emit flashcardsChanged();
}

void ApiClient::createFlashcard(
    const std::optional<int> nodeId,
    const QString &front,
    const QString &back
) {
    const QString path = nodeId ? QString("/domain-nodes/%1/flashcards").arg(*nodeId)
                                : "/flashcards";
    sendChange(path, "POST", {{"front", front}, {"back", back}}, &ApiClient::flashcardCreated,
               [this, nodeId](const bool success) {
                   if (success) notifyFlashcardsChanged(nodeId);
               });
}

void ApiClient::updateFlashcardField(
    const std::optional<int> nodeId,
    const int id,
    const FlashcardField field,
    const QJsonValue &value,
    const std::optional<int> otherNodeId
) {
    const QString path = QString("/flashcards/%1/fields/%2").arg(id).arg(static_cast<int>(field));
    sendChange(path, "PATCH", {{"value", value}}, &ApiClient::flashcardUpdated,
               [this, nodeId, otherNodeId](const bool success) {
                   if (success) notifyFlashcardsChanged(nodeId, otherNodeId);
               });
}

void ApiClient::deleteFlashcard(const std::optional<int> nodeId, const int id) {
    sendChange(QString("/flashcards/%1").arg(id), "DELETE", {}, nullptr,
               [this, nodeId](const bool success) {
                   if (success) notifyFlashcardsChanged(nodeId);
               });
}

static Document parseDocument(const QJsonObject &object) {
    Document document{
        .domainNodeId = object["domain_node_id"].toInt(),
        .content = object["content"].toString()
    };

    if (!object["completeness_level_id"].isNull()) {
        document.completenessLevelId = object["completeness_level_id"].toInt();
    }
    if (!object["flashcard_status_id"].isNull()) {
        document.flashcardStatusId = object["flashcard_status_id"].toInt();
    }
    if (!object["verification_status_id"].isNull()) {
        document.verificationStatusId = object["verification_status_id"].toInt();
    }
    if (!object["verification_level_id"].isNull()) {
        document.verificationLevelId = object["verification_level_id"].toInt();
    }

    return document;
}

QUrl ApiClient::buildUrl(const QString &path) {
    QUrl url;

    url.setScheme(SCHEME);
    url.setHost(HOST);
    url.setPort(PORT);
    url.setPath(QString(BASE_PATH) + path);

    return url;
}

void ApiClient::checkServer(LoadFinished finished) {
    QUrl url = buildUrl({});
    url.setPath("/health");
    QNetworkRequest request(url);
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    request.setTransferTimeout(3000);
    auto *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        const bool reachable = requestSucceeded(reply) && reply->readAll() == "OK";
        reply->deleteLater();
        finished(reachable);
    });
}

QNetworkReply *ApiClient::getData(const QString &path, const LoadFinished &finished) {
    return getData(path, static_cast<bool>(finished));
}

QNetworkReply *ApiClient::getData(const QString &path, const bool handleErrorLocally) {
    QNetworkRequest request(buildUrl(path));
    if (handleErrorLocally) {
        request.setAttribute(HANDLE_ERROR_LOCALLY, true);
        request.setTransferTimeout(10000);
    }
    return manager.get(request);
}

void ApiClient::getMetadata(LoadFinished finished) {
    if (metadataLoaded) {
        emit metadataReceived();
        if (finished) finished(true);
        return;
    }
    if (metadataLoading) {
        return;
    }

    metadataLoading = true;
    auto *reply = getData(PATH_METADATA, finished);

    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        metadataLoading = false;
        QJsonDocument response;
        if (!readJson(reply, "Metadaten laden", response) || !response.isObject()) {
            if (!finished && !response.isNull() && !response.isObject()) {
                emit requestFailed("Metadaten laden: Unerwartetes Datenformat");
            }
            reply->deleteLater();
            if (finished) finished(false);
            return;
        }

        const QJsonObject object = response.object();
        Metadata metadata{};

        const QJsonArray knowledgeLevels = object["knowledge_levels"].toArray();
        for (const QJsonValue &value : knowledgeLevels) {
            const QJsonObject level = value.toObject();
            metadata.knowledgeLevels.push_back({
                .id = level["id"].toInt(),
                .name = level["name"].toString(),
                .displayName = level["display_name"].toString(),
                .description = level["description"].toString()
            });
        }
        metadata.documentCompletenessLevels = parseMetadataItems(object["document_completeness_levels"].toArray());
        metadata.documentFlashcardStatuses = parseMetadataItems(object["document_flashcard_statuses"].toArray());
        metadata.documentVerificationStatuses = parseMetadataItems(object["document_verification_statuses"].toArray());
        metadata.documentVerificationLevels = parseMetadataItems(object["document_verification_levels"].toArray());
        metadata.ideaPhases = parseMetadataItems(object["idea_phases"].toArray());
        metadata.ideaStates = parseMetadataItems(object["idea_states"].toArray());
        metadata.mediaRatings = parseMetadataItems(object["media_ratings"].toArray());
        metadata.personCategories = parseMetadataItems(object["person_categories"].toArray());
        metadata.systemTaskStates = parseMetadataItems(object["systemtask_states"].toArray());
        metadata.importanceLevels = parseMetadataItems(object["importance_levels"].toArray());
        metadata.urgencyLevels = parseMetadataItems(object["urgency_levels"].toArray());

        const QJsonArray retentionClasses = object["flashcard_retention_classes"].toArray();
        for (const QJsonValue &value : retentionClasses) {
            const QJsonObject level = value.toObject();
            FlashcardRetentionClass retentionClass{
                .id = level["id"].toInt(),
                .name = level["name"].toString(),
                .desiredRetention = level["desired_retention"].toDouble()
            };

            if (!level["display_name"].isNull()) {
                retentionClass.displayName = level["display_name"].toString();
            }

            metadata.flashcardRetentionClasses.push_back(retentionClass);
        }

        loadedMetadata = std::move(metadata);
        metadataLoaded = true;
        emit metadataReceived();
        reply->deleteLater();
        if (finished) finished(true);
    });
}

void ApiClient::getEntityFieldVersions(const int entityId) {
    QNetworkReply *reply = manager.get(QNetworkRequest(buildUrl(
        "/entities/" + QString::number(entityId) + "/versions"
    )));
    connect(reply, &QNetworkReply::finished, this, [this, reply, entityId] {
        QJsonDocument response;
        if (!readJson(reply, "Versionshistorie laden", response) || !response.isArray()) {
            if (!response.isNull() && !response.isArray()) {
                emit requestFailed("Versionshistorie laden: Unerwartetes Datenformat");
            }
            emit entityFieldVersionsLoadFailed(entityId);
            reply->deleteLater();
            return;
        }

        std::vector<EntityFieldVersion> versions;
        const QJsonArray versionItems = response.array();
        for (const QJsonValue &value : versionItems) {
            const QJsonObject object = value.toObject();
            versions.push_back({
                .version = object["version"].toInt(),
                .fieldName = object["field_name"].toString(),
                .oldValue = object["old_value"],
                .newValue = object["new_value"],
                .changedAt = QDateTime::fromString(
                    object["changed_at"].toString(),
                    Qt::ISODate
                )
            });
        }
        emit entityFieldVersionsReceived(entityId, versions);
        reply->deleteLater();
    });
}

void ApiClient::getDomainTree(LoadFinished finished) {
    getDomainTree(*this, [this](const std::vector<MetadataItem> &domains, const std::vector<DomainNode> &nodes) {
        emit domainTreeReceived(domains, nodes);
    }, std::move(finished));
}

void ApiClient::getDomainTree(
    QObject &context,
    std::function<void(const std::vector<MetadataItem> &, const std::vector<DomainNode> &)> received,
    LoadFinished finished
) {
    auto *reply = getData("/domain-tree", finished);

    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received), finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Knowledge Domains laden", response) || !response.isObject()) {
            if (!finished && !response.isNull() && !response.isObject()) {
                emit requestFailed("Knowledge Domains laden: Unerwartetes Datenformat");
            }
            if (finished) finished(false);
            return;
        }
        const QJsonObject object = response.object();
        const std::vector<MetadataItem> domains = parseMetadataItems(object["domains"].toArray());
        std::vector<DomainNode> nodes;

        const QJsonArray nodeItems = object["nodes"].toArray();
        for (const QJsonValue &value : nodeItems) {
            nodes.push_back(parseDomainNode(value.toObject()));
        }

        received(domains, nodes);
        if (finished) finished(true);
    });
}

void ApiClient::updateDomain(
    const int id,
    const std::optional<QString> &color,
    const IconAppearance &icon
) {
    QNetworkRequest request(buildUrl("/domains/" + QString::number(id)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    auto json = ApiJson::fromIconAppearance(icon);
    json["color"] = color ? QJsonValue(*color) : QJsonValue::Null;

    QNetworkReply *reply = manager.sendCustomRequest(
        request,
        "PATCH",
        QJsonDocument(json).toJson()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Knowledge Domain aktualisieren", response) && response.isObject()) {
            emit domainUpdated(parseMetadataItem(response.object()));
        }
        reply->deleteLater();
    });
}

void ApiClient::createDomainNode(const int parentId, const QString &name) {
    QNetworkRequest networkRequest(buildUrl(
        "/domain-nodes/" + QString::number(parentId) + "/children"
    ));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["name"] = name;
    QNetworkReply *reply = manager.post(networkRequest, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Knowledge Node erstellen", response)
            && response.isObject()) {
            emit domainNodeCreated(parseDomainNode(response.object()));
        } else if (!response.isNull() && !response.isObject()) {
            emit requestFailed("Knowledge Node erstellen: Ungültige Serverantwort");
        }

        reply->deleteLater();
    });
}

void ApiClient::createRootDomainNode(const std::optional<int> domainId, const QString &name) {
    const QString path = domainId
        ? QString("/domains/%1/nodes").arg(*domainId)
        : QString("/domain-nodes");
    QNetworkRequest networkRequest(buildUrl(path));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["name"] = name;
    QNetworkReply *reply = manager.post(networkRequest, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Knowledge Node erstellen", response)
            && response.isObject()) {
            emit domainNodeCreated(parseDomainNode(response.object()));
        } else if (!response.isNull() && !response.isObject()) {
            emit requestFailed("Knowledge Node erstellen: Ungültige Serverantwort");
        }

        reply->deleteLater();
    });
}

void ApiClient::deleteDomainNode(const int id) {
    const QNetworkRequest request(buildUrl("/domain-nodes/" + QString::number(id)));
    QNetworkReply *reply = manager.deleteResource(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        if (requestSucceeded(reply)) {
            emit domainNodeDeleted(id);
        }

        reply->deleteLater();
    });
}

void ApiClient::updateDomainNodeField(
    const int id,
    const DomainNodeField field,
    const QJsonValue &value
) {
    QNetworkRequest networkRequest(buildUrl(
        "/domain-nodes/" + QString::number(id)
        + "/fields/" + QString::number(static_cast<int>(field))
    ));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["value"] = value;
    QNetworkReply *reply = manager.sendCustomRequest(
        networkRequest,
        "PATCH",
        QJsonDocument(json).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply, id, field, value] {
        if (requestSucceeded(reply)) {
            emit domainNodeFieldUpdated(id, field, value);
        }

        reply->deleteLater();
    });
}

void ApiClient::updateDomainNodeContext(
    const int nodeId, const std::optional<int> contextId, const std::vector<int> &goalIds
) {
    sendChange(
        QString("/domain-nodes/%1/context").arg(nodeId), "PUT",
        {{"context_id", contextId ? QJsonValue(*contextId) : QJsonValue(QJsonValue::Null)},
         {"goal_ids", ApiJson::fromIds(goalIds)}},
        nullptr, [this, nodeId, contextId](const bool success) {
            if (success) {
                emit domainNodeContextUpdated(nodeId, contextId);
                emit goalsChanged();
            }
        }
    );
}

void ApiClient::updatePursuit(const int nodeId, const PursuitGoals &goals) {
    QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/pursuit"
    ));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const auto jsonId = [](const std::optional<int> id) {
        return id ? QJsonValue(*id) : QJsonValue(QJsonValue::Null);
    };
    const QJsonObject json{
        {"knowledge_level_id", jsonId(goals.knowledgeLevelId)},
        {"completeness_level_id", jsonId(goals.completenessLevelId)},
        {"flashcard_status_id", jsonId(goals.flashcardStatusId)},
        {"verification_status_id", jsonId(goals.verificationStatusId)},
        {"verification_level_id", jsonId(goals.verificationLevelId)}
    };
    QNetworkReply *reply = manager.put(request, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId, goals] {
        if (requestSucceeded(reply)) {
            emit pursuitUpdated(nodeId, goals);
        }
        reply->deleteLater();
    });
}

void ApiClient::createDocument(const int nodeId) {
    QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/document"
    ));
    QNetworkReply *reply = manager.post(request, QByteArray());

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        QJsonDocument response;
        if (!readJson(reply, "Aufschrieb erstellen", response) || !response.isObject()) {
            if (!response.isNull() && !response.isObject()) {
                emit requestFailed("Aufschrieb erstellen: Unerwartetes Datenformat");
            }
            emit documentCreationFailed(nodeId);
            reply->deleteLater();
            return;
        }

        emit documentCreated(parseDocument(response.object()));
        reply->deleteLater();
    });
}

void ApiClient::getDocument(const int nodeId) {
    const QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/document"
    ));
    QNetworkReply *reply = manager.get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        QJsonDocument response;
        if (!readJson(reply, "Aufschrieb laden", response) || !response.isObject()) {
            if (!response.isNull() && !response.isObject()) {
                emit requestFailed("Aufschrieb laden: Unerwartetes Datenformat");
            }
            emit documentLoadFailed(nodeId);
            reply->deleteLater();
            return;
        }

        emit documentReceived(parseDocument(response.object()));
        reply->deleteLater();
    });
}

void ApiClient::updateDocument(const int nodeId, const QString &content) {
    QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/document"
    ));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["content"] = content;
    QNetworkReply *reply = manager.put(request, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        emit documentUpdated(
            nodeId,
            requestSucceeded(reply)
        );
        reply->deleteLater();
    });
}

void ApiClient::deleteDocument(const int nodeId) {
    const QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/document"
    ));
    QNetworkReply *reply = manager.deleteResource(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        if (requestSucceeded(reply)) {
            emit documentDeleted(nodeId);
        }
        reply->deleteLater();
    });
}

void ApiClient::getDocumentVersions(const int nodeId) {
    QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId) + "/document/versions"
    ));
    QNetworkReply *reply = manager.get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        QJsonDocument response;
        if (!readJson(reply, "Aufschrieb-Versionshistorie laden", response)
            || !response.isArray()) {
            emit documentVersionsLoadFailed(nodeId);
            reply->deleteLater();
            return;
        }

        std::vector<DocumentVersion> versions;
        const QJsonArray versionItems = response.array();
        for (const QJsonValue &value : versionItems) {
            const QJsonObject object = value.toObject();
            versions.push_back({
                .version = object["version"].toInt(),
                .content = object["content"].toString(),
                .capturedAt = QDateTime::fromString(
                    object["captured_at"].toString(),
                    Qt::ISODate
                )
            });
        }
        emit documentVersionsReceived(nodeId, versions);
        reply->deleteLater();
    });
}

void ApiClient::restoreDocumentVersion(const int nodeId, const int version) {
    QNetworkRequest request(buildUrl(
        "/domain-nodes/" + QString::number(nodeId)
        + "/document/versions/" + QString::number(version) + "/restore"
    ));
    QNetworkReply *reply = manager.post(request, QByteArray());

    connect(reply, &QNetworkReply::finished, this, [this, reply, nodeId] {
        QJsonDocument response;
        if (!readJson(reply, "Aufschrieb-Version wiederherstellen", response)
            || !response.isObject()) {
            emit documentVersionRestoreFailed(nodeId);
            reply->deleteLater();
            return;
        }

        emit documentVersionRestored(parseDocument(response.object()));
        reply->deleteLater();
    });
}

void ApiClient::getDueFlashcards() {
    requestDueFlashcards(true);
}

void ApiClient::getDueFlashcardCount(LoadFinished finished) {
    requestDueFlashcards(false, std::move(finished));
}

void ApiClient::requestDueFlashcards(const bool includeFlashcards, LoadFinished finished) {
    auto *reply = getData(PATH_FLASHCARDS, finished);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, includeFlashcards, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Lernkarten laden", response) || !response.isArray()) {
            if (!finished && !response.isNull() && !response.isArray()) {
                emit requestFailed("Lernkarten laden: Unerwartetes Datenformat");
            }
            emit dueFlashcardsLoadFailed();
            reply->deleteLater();
            if (finished) finished(false);
            return;
        }

        const QJsonArray jsonArray = response.array();
        emit dueFlashcardCountReceived(jsonArray.size());

        if (!includeFlashcards) {
            reply->deleteLater();
            if (finished) finished(true);
            return;
        }

        std::vector<FlashcardReviewQueueItem> flashcards;

        for (const QJsonValue &value: jsonArray) {
            FlashcardReviewQueueItem flashcard{};
            QJsonObject object = value.toObject();

            flashcard.id = object["id"].toInt();
            flashcard.front = object["front"].toString();
            flashcard.back = object["back"].toString();
            flashcard.hint = object["hint"].toString();
            flashcard.reviewStateId = static_cast<std::int16_t>(object["review_state_id"].toInt());
            flashcard.learningStep = static_cast<std::int16_t>(object["learning_step"].toInt());
            flashcard.retentionClassId = object["retention_class_id"].toInt();
            flashcard.comments = parseComments(object["comments"].toArray());

            if (!object["stability"].isNull()) {
                flashcard.stability = static_cast<float>(object["stability"].toDouble());
            }

            if (!object["difficulty"].isNull()) {
                flashcard.difficulty = static_cast<float>(object["difficulty"].toDouble());
            }

            const QJsonObject preview = object["preview"].toObject();
            flashcard.preview.again = static_cast<float>(preview["again"].toDouble());
            flashcard.preview.hard = static_cast<float>(preview["hard"].toDouble());
            flashcard.preview.good = static_cast<float>(preview["good"].toDouble());
            flashcard.preview.easy = static_cast<float>(preview["easy"].toDouble());

            flashcards.push_back(flashcard);
        }

        emit flashcardsReceived(flashcards);

        reply->deleteLater();
    });
}

void ApiClient::getFlashcardSessions() {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/flashcard-sessions")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Lernsessions laden", response) && response.isArray()) {
            std::vector<FlashcardSession> sessions;
            const QJsonArray items = response.array();
            for (const QJsonValue &item : items) {
                const auto object = item.toObject();
                sessions.push_back({
                    .id = object["id"].toInt(),
                    .startedAt = QDateTime::fromString(object["started_at"].toString(), Qt::ISODate),
                    .endedAt = QDateTime::fromString(object["ended_at"].toString(), Qt::ISODate),
                    .cardCount = object["card_count"].toInteger()
                });
            }
            emit flashcardSessionsReceived(sessions);
        }
        reply->deleteLater();
    });
}

void ApiClient::startFlashcardSession(
    QObject &context,
    std::function<void(std::optional<int>)> finished
) {
    auto *reply = manager.post(QNetworkRequest(buildUrl("/flashcard-sessions")), QByteArray{});
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context,
            [this, reply, finished = std::move(finished)] {
                QJsonDocument response;
                if (readJson(reply, "Lernsession starten", response) && response.isObject()) {
                    finished(response.object()["id"].toInt());
                } else {
                    finished(std::nullopt);
                }
            });
}

void ApiClient::endFlashcardSession(const int sessionId, const bool inactive) {
    QNetworkRequest request(buildUrl("/flashcard-sessions/" + QString::number(sessionId) + "/end"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{{"inactive", inactive}};
    auto *reply = manager.post(request, QJsonDocument(body).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            getFlashcardSessions();
        }
        reply->deleteLater();
    });
}

void ApiClient::rateFlashcard(const int id, const int sessionId, const ReviewFlashcard reviewFlashcard) {
    QNetworkRequest networkRequest(buildUrl("/flashcards/" + QString::number(id) + "/reviews"));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["session_id"] = sessionId;
    json["rating"] = reviewFlashcard.rating;
    json["duration_ms"] = reviewFlashcard.durationMs;

    QNetworkReply *reply = manager.post(networkRequest, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit flashcardRated();
        } else {
            emit flashcardRatingFailed();
        }

        reply->deleteLater();
    });
}

void ApiClient::getRoutines() {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/routines")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Routinen laden", response) && response.isArray()) {
            const QTimeZone zone("Europe/Berlin");
            std::vector<Routine> routines;
            for (const QJsonValue &value : response.array()) {
                const QJsonObject object = value.toObject();
                const QString start = object["start_at"].toString();
                Routine routine{
                    .id = object["id"].toInt(),
                    .entityId = object["entity_id"].toInt(),
                    .settings = {
                        .name = object["name"].toString(),
                        .systemRoutineTypeKey = object["system_routine_type_key"].toString(),
                        .workoutPlanId = object["workout_plan_id"].toInt(),
                        .isActive = object["is_active"].toBool(),
                        .recurrenceRule = object["recurrence_rule"].toString(),
                        .startAt = QDateTime(QDate::fromString(start.section('T', 0, 0), Qt::ISODate),
                                             QTime::fromString(start.section('T', 1), Qt::ISODate), zone)
                    },
                    .nextScheduledAt = QDateTime::fromString(object["next_scheduled_at"].toString(), Qt::ISODate),
                    .pastExecutionCount = object["past_execution_count"].toInteger(),
                    .comments = parseComments(object["comments"].toArray())
                };
                if (object["end_on"].isString()) {
                    routine.settings.endOn = QDate::fromString(object["end_on"].toString(), Qt::ISODate);
                }
                if (object["max_occurrences"].isDouble()) {
                    routine.settings.maxOccurrences = object["max_occurrences"].toInt();
                }
                if (object["estimated_duration_minutes"].isDouble()) {
                    routine.settings.estimatedDurationMinutes = object["estimated_duration_minutes"].toInt();
                }
                routine.settings.flexiblePeriod = object["flexible_period"].toString();
                routine.settings.occurrencesPerPeriod = object["occurrences_per_period"].toInt();
                routine.settings.expirationPolicy = object["expiration_policy"].toString();
                routines.push_back(std::move(routine));
            }
            emit routinesReceived(routines);
        }
        reply->deleteLater();
    });
}

void ApiClient::getSystemRoutineTypes() {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/routines/system-types")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Systemroutinen laden", response) && response.isArray()) {
            std::vector<SystemRoutineType> types;
            for (const QJsonValue &value : response.array()) {
                const QJsonObject type = value.toObject();
                types.push_back({
                    .key = type["key"].toString(),
                    .name = type["name"].toString(),
                    .isCreated = type["is_created"].toBool()
                });
            }
            emit systemRoutineTypesReceived(types);
        }
        reply->deleteLater();
    });
}

static QJsonObject routineJson(const RoutineSettings &routine) {
    QJsonObject json{
        {"name", routine.name},
        {"is_active", routine.isActive},
        {"start_at", routine.startAt.toString("yyyy-MM-dd'T'HH:mm:ss")},
        {"expiration_policy", routine.expirationPolicy},
        {"estimated_duration_minutes", routine.estimatedDurationMinutes
            ? QJsonValue(*routine.estimatedDurationMinutes) : QJsonValue(QJsonValue::Null)}
    };
    if (routine.flexiblePeriod.isEmpty()) {
        json["recurrence_rule"] = routine.recurrenceRule;
    } else {
        json["flexible_period"] = routine.flexiblePeriod;
        json["occurrences_per_period"] = routine.occurrencesPerPeriod;
    }
    if (!routine.systemRoutineTypeKey.isEmpty()) {
        json["system_routine_type_key"] = routine.systemRoutineTypeKey;
    }
    if (routine.workoutPlanId != 0) {
        json["workout_plan_id"] = routine.workoutPlanId;
    }
    if (routine.endOn) {
        json["end_on"] = routine.endOn->toString(Qt::ISODate);
    }
    if (routine.maxOccurrences) {
        json["max_occurrences"] = *routine.maxOccurrences;
    }
    return json;
}

void ApiClient::createRoutine(const RoutineSettings &routine) {
    QNetworkRequest request(buildUrl("/routines"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const bool isSystemRoutine = !routine.systemRoutineTypeKey.isEmpty();
    auto *reply = manager.post(request, QJsonDocument(routineJson(routine)).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply, isSystemRoutine] {
        if (requestSucceeded(reply)) {
            emit routineCreated();
            if (isSystemRoutine) {
                getSystemRoutineTypes();
            }
        }
        reply->deleteLater();
    });
}

void ApiClient::updateRoutine(const int id, const RoutineSettings &routine) {
    QNetworkRequest request(buildUrl("/routines/" + QString::number(id)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = manager.put(request, QJsonDocument(routineJson(routine)).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit routinesChanged();
        }
        reply->deleteLater();
    });
}

void ApiClient::scheduleRoutineExecution(const int id, const QDateTime &scheduledAt) {
    QNetworkRequest request(buildUrl("/routine-executions/" + QString::number(id) + "/schedule"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonValue value = scheduledAt.isValid()
        ? QJsonValue(scheduledAt.toUTC().toString(Qt::ISODate))
        : QJsonValue(QJsonValue::Null);
    auto *reply = manager.put(request, QJsonDocument(QJsonObject{{"scheduled_at", value}}).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit calendarEntryUpdated();
        }
        reply->deleteLater();
    });
}

void ApiClient::deleteRoutine(const int id) {
    auto *reply = manager.deleteResource(QNetworkRequest(buildUrl("/routines/" + QString::number(id))));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            emit routinesChanged();
            getSystemRoutineTypes();
        }
        reply->deleteLater();
    });
}

void ApiClient::generateRoutineExecutions(LoadFinished finished) {
    QNetworkRequest request(buildUrl("/routines/generate-executions"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (finished) {
        request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    }
    QNetworkReply *reply = manager.post(request, QByteArray());

    connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
        const bool generated = requestSucceeded(reply);
        reply->deleteLater();
        if (finished) {
            finished(generated);
        }
        if (generated) {
            emit routineExecutionsGenerated();
        }
    });
}
