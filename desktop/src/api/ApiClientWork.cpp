#include "ApiClient.h"
#include "ApiJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <array>
#include <utility>

static QJsonValue ratingValue(const std::optional<int> id) {
    return id ? QJsonValue(*id) : QJsonValue(QJsonValue::Null);
}

static QString relationsPath(const RelationSource source, const int id) {
    return (source == RelationSource::Task ? QStringLiteral("/tasks/%1/relations")
                                           : QStringLiteral("/journal/entries/%1/relations")).arg(id);
}

static constexpr std::array relationTargetNames{
    "task", "domain_node", "idea", "calendar_entry"
};

static std::optional<RelationTarget> parseRelationTarget(const QJsonObject &object) {
    const QString name = object["target_kind"].toString();
    const auto kind = std::ranges::find_if(relationTargetNames, [&name](const char *candidate) {
        return name == QLatin1StringView(candidate);
    });
    if (kind == relationTargetNames.end()) {
        return std::nullopt;
    }
    return RelationTarget{object["target_id"].toInt(), object["target_name"].toString(),
                          static_cast<RelationTargetKind>(kind - relationTargetNames.begin())};
}

std::vector<EntityRelation> ApiClient::parseRelations(const QJsonArray &array) {
    std::vector<EntityRelation> relations;
    relations.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        const auto target = parseRelationTarget(object);
        if (!target) {
            continue;
        }
        relations.push_back({
            .id = object["id"].toInt(),
            .targetId = target->id,
            .targetName = target->name,
            .targetKind = target->kind,
            .type = static_cast<TaskRelationType>(object["relation_type_id"].toInt()),
        });
    }
    return relations;
}

void ApiClient::getTasks(LoadFinished finished) {
    const bool handleErrorLocally = static_cast<bool>(finished);
    requestTasks(*this, handleErrorLocally, [this, finished = std::move(finished)](auto tasks) {
        if (tasks) {
            emit taskReceived(*tasks);
        } else {
            emit tasksLoadFailed();
        }
        if (finished) finished(tasks.has_value());
    });
}

void ApiClient::getTasks(QObject &context, std::function<void(std::optional<std::vector<Task>>)> finished) {
    requestTasks(context, true, std::move(finished));
}

void ApiClient::requestTasks(
    QObject &context,
    const bool handleErrorLocally,
    std::function<void(std::optional<std::vector<Task>>)> finished
) {
    auto *reply = getData(PATH_TASKS, handleErrorLocally);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, handleErrorLocally, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Aufgaben laden", response) || !response.isArray()) {
            if (!handleErrorLocally && !response.isNull() && !response.isArray()) {
                emit requestFailed("Aufgaben laden: Unerwartetes Datenformat");
            }
            finished(std::nullopt);
            return;
        }

        std::vector<Task> tasks;

        const QJsonArray jsonArray = response.array();

        for (const QJsonValue &value: jsonArray) {
            Task task{};
            QJsonObject object = value.toObject();

            task.id = object["id"].toInt();
            task.name = object["name"].toString();
            task.tags = ApiJson::toAssignedTags(object["tags"]);
            const QJsonArray contextIds = object["context_ids"].toArray();
            for (const QJsonValue &contextId : contextIds) {
                task.contextIds.push_back(contextId.toInt());
            }
            if (!object["domain_node_id"].isNull()) {
                task.domainNodeId = object["domain_node_id"].toInt();
            }
            task.domainNodeName = object["domain_node_name"].toString();
            task.stateId = object["state_id"].toInt();
            if (object["importance_id"].isDouble()) {
                task.importanceId = object["importance_id"].toInt();
            }
            if (object["urgency_id"].isDouble()) {
                task.urgencyId = object["urgency_id"].toInt();
            }
            task.dueAt = QDateTime::fromString(object["due_at"].toString(), Qt::ISODate).toLocalTime();
            task.comments = parseComments(object["comments"].toArray());
            task.relations = parseRelations(object["relations"].toArray());
            if (object["estimated_effort_minutes"].isDouble()) {
                task.estimatedEffortMinutes = object["estimated_effort_minutes"].toInt();
            }
            if (object["routine_execution_id"].isDouble()) {
                task.routine = RoutineTask{
                    .executionId = object["routine_execution_id"].toInt(),
                    .routineId = object["routine_id"].toInt(),
                    .systemTypeKey = object["routine_system_type_key"].toString(),
                    .workoutPlanId = object["workout_plan_id"].toInt(),
                    .windowStart = QDateTime::fromString(object["routine_window_start"].toString(), Qt::ISODate),
                    .windowEnd = QDateTime::fromString(object["routine_window_end"].toString(), Qt::ISODate),
                    .scheduledAt = QDateTime::fromString(object["routine_scheduled_at"].toString(), Qt::ISODate),
                    .canUnschedule = object["routine_can_unschedule"].toBool()
                };
            }

            tasks.push_back(task);
        }

        finished(std::move(tasks));
    });
}

void ApiClient::getRelations(
    const RelationSource source, const int id, QObject &context,
    std::function<void(std::optional<std::vector<EntityRelation>>)> finished
) {
    auto *reply = getData(relationsPath(source, id), true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Beziehungen laden", response) || !response.isArray()) {
            finished(std::nullopt);
            return;
        }

        finished(parseRelations(response.array()));
    });
}

void ApiClient::getAdditionalJournalRelationTargets(
    QObject &context, std::function<void(std::optional<std::vector<RelationTarget>>)> finished
) {
    auto *reply = getData(QStringLiteral("/journal/relation-targets"), true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Beziehungsziele laden", response) || !response.isArray()) {
            finished(std::nullopt);
            return;
        }
        std::vector<RelationTarget> targets;
        for (const QJsonValue &value : response.array()) {
            if (auto target = parseRelationTarget(value.toObject())) {
                targets.push_back(std::move(*target));
            }
        }
        finished(std::move(targets));
    });
}

void ApiClient::createRelation(
    const RelationSource source, const int id, const int targetId, const RelationTargetKind targetKind,
    const TaskRelationType type, QObject &context, std::function<void(int)> finished
) {
    QJsonObject body{
        {"target_id", targetId},
        {"target_kind", relationTargetNames.at(static_cast<size_t>(targetKind))}
    };
    if (source == RelationSource::Task) {
        body.insert("relation_type_id", static_cast<int>(type));
    }
    sendRelationChange(source, relationsPath(source, id), "POST", body, context, std::move(finished));
}

void ApiClient::deleteRelation(
    const RelationSource source, const int id, const int relationId, QObject &context,
    std::function<void(int)> finished
) {
    sendRelationChange(source, relationsPath(source, id) + "/" + QString::number(relationId),
                       "DELETE", {}, context, std::move(finished));
}

void ApiClient::sendRelationChange(
    const RelationSource source, const QString &path, const QByteArray &method, const QJsonObject &body,
    QObject &context, std::function<void(int)> finished
) {
    QNetworkRequest request(buildUrl(path));
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    QByteArray data;
    if (!body.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        data = QJsonDocument(body).toJson();
    }
    auto *reply = manager.sendCustomRequest(request, method, data);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply, source] {
        if (!requestSucceeded(reply)) {
            return;
        }
        if (source == RelationSource::Task) {
            getTasks();
        } else {
            emit journalEntriesChanged();
        }
    });
    connect(reply, &QNetworkReply::finished, &context, [reply, finished = std::move(finished)] {
        finished(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
    });
}

void ApiClient::createTask(const CreateTask &task) {
    QNetworkRequest networkRequest(buildUrl(PATH_TASKS));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject json;
    json["name"] = task.name;
    json["context_ids"] = ApiJson::fromIds(task.contextIds);
    json["importance_id"] = ratingValue(task.importanceId);
    json["urgency_id"] = ratingValue(task.urgencyId);
    json["domain_node_id"] = task.domainNodeId.has_value()
        ? QJsonValue(*task.domainNodeId)
        : QJsonValue(QJsonValue::Null);
    json["due_at"] = task.dueAt.isValid()
        ? QJsonValue(task.dueAt.toUTC().toString(Qt::ISODateWithMs))
        : QJsonValue(QJsonValue::Null);

    QNetworkReply *reply = manager.post(networkRequest, QJsonDocument(json).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 201) {
            emit taskCreated();
        }

        reply->deleteLater();
    });
}

void ApiClient::updateTaskRatings(
    const Task &task,
    const std::optional<int> importanceId,
    const std::optional<int> urgencyId
) {
    QJsonObject payload;
    if (importanceId != task.importanceId) {
        payload["importance_id"] = ratingValue(importanceId);
    }
    if (urgencyId != task.urgencyId) {
        payload["urgency_id"] = ratingValue(urgencyId);
    }
    if (payload.isEmpty()) {
        return;
    }

    QNetworkRequest request(buildUrl(QStringLiteral("/entities/%1/ratings").arg(task.id)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = manager.sendCustomRequest(request, "PATCH", QJsonDocument(payload).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204) {
            emit taskUpdated();
        }
        reply->deleteLater();
    });
}

void ApiClient::updateTaskField(
    const int id,
    const TaskField field,
    const QJsonValue &value,
    LoadFinished finished
) {
    QNetworkRequest networkRequest(buildUrl(
        "/tasks/" + QString::number(id)
        + "/fields/" + QString::number(static_cast<int>(field))
    ));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const bool isState = field == TaskField::StateId;
    networkRequest.setAttribute(HANDLE_ERROR_LOCALLY, isState);

    QJsonObject json;
    json["value"] = value;

    QNetworkReply *reply = manager.sendCustomRequest(
        networkRequest,
        "PATCH",
        QJsonDocument(json).toJson()
    );

    connect(reply, &QNetworkReply::finished, this, [this, reply, isState, finished = std::move(finished)] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool completed = isState && status == 200;
        const bool succeeded = reply->error() == QNetworkReply::NoError && (status == 204 || completed);
        if (succeeded) {
            if (completed) {
                const auto response = QJsonDocument::fromJson(reply->readAll()).object();
                const QString name = response["completed_task_name"].toString();
                if (!name.isEmpty()) emit taskCompleted(name);
            }
            emit taskUpdated();
        } else if (isState) {
            emit requestFailed(status == 409
                ? "Der Aufgabenstatus kann erst geändert werden, wenn alle Abhängigkeiten abgeschlossen sind."
                : "Der Aufgabenstatus konnte nicht geändert werden.");
        }

        reply->deleteLater();
        if (finished) finished(succeeded);
    });
}

void ApiClient::deleteTask(const int id) {
    const QNetworkRequest networkRequest(buildUrl("/tasks/" + QString::number(id)));
    QNetworkReply *reply = manager.deleteResource(networkRequest);

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204) {
            emit taskDeleted();
        }

        reply->deleteLater();
    });
}

void ApiClient::updateTaskContexts(const int id, const std::vector<int> &contextIds, const std::vector<int> &goalIds) {
    sendChange(
        QString("%1/%2/contexts").arg(PATH_TASKS).arg(id), "PUT",
        {{"context_ids", ApiJson::fromIds(contextIds)},
         {"goal_ids", ApiJson::fromIds(goalIds)}},
        &ApiClient::taskUpdated, [this](const bool success) {
            if (success) {
                emit goalsChanged();
            }
        }
    );
}

void ApiClient::getCalendarEntries() {
    const QNetworkRequest request(buildUrl(PATH_CALENDAR_ENTRIES));
    QNetworkReply *reply = manager.get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (!readJson(reply, "Kalendereinträge laden", response) || !response.isArray()) {
            if (!response.isNull() && !response.isArray()) {
                emit requestFailed("Kalendereinträge laden: Unerwartetes Datenformat");
            }
            reply->deleteLater();
            return;
        }

        std::vector<CalendarEntry> entries;
        const QJsonArray entryItems = response.array();
        for (const QJsonValue &value : entryItems) {
            const QJsonObject object = value.toObject();
            CalendarEntry entry{
                .id = object["id"].toInt(),
                .name = object["name"].toString(),
                .startAt = QDateTime::fromString(object["start_at"].toString(), Qt::ISODate)
            };
            if (!object["end_at"].isNull()) {
                entry.endAt = QDateTime::fromString(object["end_at"].toString(), Qt::ISODate);
            }
            if (!object["systemtask_id"].isNull()) {
                entry.systemTaskId = object["systemtask_id"].toInt();
            }
            if (!object["routine_execution_id"].isNull()) {
                entry.routineExecutionId = object["routine_execution_id"].toInt();
            }
            entry.routineSystemTypeKey = object["routine_system_type_key"].toString();
            if (const auto id = object["context_id"]; id.isDouble()) {
                entry.contextId = id.toInt();
            }
            entry.isLocked = object["is_locked"].toBool();
            entries.push_back(entry);
        }

        emit calendarEntriesReceived(entries);
        reply->deleteLater();
    });
}

static QJsonDocument calendarEntryJson(const CreateCalendarEntry &entry) {
    return QJsonDocument(QJsonObject{
        {"name", entry.name},
        {"start_at", entry.startAt.toUTC().toString(Qt::ISODate)},
        {"end_at", entry.endAt ? QJsonValue(entry.endAt->toUTC().toString(Qt::ISODate))
                               : QJsonValue(QJsonValue::Null)},
        {"is_reminder", entry.isReminder},
        {"systemtask_id", entry.systemTaskId ? QJsonValue(*entry.systemTaskId)
                                             : QJsonValue(QJsonValue::Null)},
        {"is_locked", entry.isLocked},
    });
}

void ApiClient::createCalendarEntry(const CreateCalendarEntry &entry) {
    QNetworkRequest request(buildUrl(PATH_CALENDAR_ENTRIES));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply *reply = manager.post(request, calendarEntryJson(entry).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 201) {
            emit calendarEntryCreated();
        }

        reply->deleteLater();
    });
}

void ApiClient::updateCalendarEntry(const int id, const CreateCalendarEntry &entry) {
    QNetworkRequest request(buildUrl(QString("%1/%2").arg(PATH_CALENDAR_ENTRIES).arg(id)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply *reply = manager.sendCustomRequest(
        request,
        "PATCH",
        calendarEntryJson(entry).toJson()
    );
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204) {
            emit calendarEntryUpdated();
        }

        reply->deleteLater();
    });
}

void ApiClient::deleteCalendarEntry(const int id) {
    const QNetworkRequest request(
        buildUrl(QString("%1/%2").arg(PATH_CALENDAR_ENTRIES).arg(id))
    );
    QNetworkReply *reply = manager.deleteResource(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204) {
            emit calendarEntryDeleted();
        }
        reply->deleteLater();
    });
}

