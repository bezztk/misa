#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>

static QJsonValue ratingValue(const std::optional<int> id) {
    return id ? QJsonValue(*id) : QJsonValue(QJsonValue::Null);
}

static QJsonArray contextIdsJson(const std::vector<int> &contextIds) {
    QJsonArray values;
    for (const int contextId : contextIds) {
        values.append(contextId);
    }
    return values;
}

static QString taskRelationsPath(const int taskId) {
    return QStringLiteral("/tasks/%1/relations").arg(taskId);
}

static std::vector<TaskRelation> parseTaskRelations(const QJsonArray &array) {
    std::vector<TaskRelation> relations;
    relations.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        relations.push_back({
            .id = object["id"].toInt(),
            .targetId = object["target_id"].toInt(),
            .targetName = object["target_name"].toString(),
            .targetKind = object["target_kind"].toString() == "person"
                ? TaskRelationTarget::Person : TaskRelationTarget::Task,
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
            task.planningCount = object["planning_count"].toInteger();
            task.comments = parseComments(object["comments"].toArray());
            task.relations = parseTaskRelations(object["relations"].toArray());
            if (object["estimated_effort_minutes"].isDouble()) {
                task.estimatedEffortMinutes = object["estimated_effort_minutes"].toInt();
            }
            if (object["routine_execution_id"].isDouble()) {
                task.routine = RoutineTask{
                    .executionId = object["routine_execution_id"].toInt(),
                    .routineId = object["routine_id"].toInt(),
                    .systemTypeKey = object["routine_system_type_key"].toString(),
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

void ApiClient::getTaskRelations(
    const int taskId, QObject &context,
    std::function<void(std::optional<std::vector<TaskRelation>>)> finished
) {
    auto *reply = getData(taskRelationsPath(taskId), true);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Beziehungen laden", response) || !response.isArray()) {
            finished(std::nullopt);
            return;
        }

        finished(parseTaskRelations(response.array()));
    });
}

void ApiClient::createTaskRelation(
    const int taskId, const int targetId, const TaskRelationTarget targetKind, const TaskRelationType type,
    QObject &context, std::function<void(int)> finished
) {
    sendTaskRelationChange(taskRelationsPath(taskId), "POST", {
        {"target_id", targetId},
        {"target_kind", targetKind == TaskRelationTarget::Person ? "person" : "task"},
        {"relation_type_id", static_cast<int>(type)},
    }, context, std::move(finished));
}

void ApiClient::deleteTaskRelation(
    const int taskId, const int relationId, QObject &context, std::function<void(int)> finished
) {
    sendTaskRelationChange(taskRelationsPath(taskId) + "/" + QString::number(relationId),
                           "DELETE", {}, context, std::move(finished));
}

void ApiClient::sendTaskRelationChange(
    const QString &path, const QByteArray &method, const QJsonObject &body,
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
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (requestSucceeded(reply)) {
            getTasks();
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
    json["context_ids"] = contextIdsJson(task.contextIds);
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
    const QJsonValue &value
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

    connect(reply, &QNetworkReply::finished, this, [this, reply, isState] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && status == 204) {
            emit taskUpdated();
        } else if (isState) {
            emit requestFailed(status == 409
                ? "Der Aufgabenstatus kann erst geändert werden, wenn alle Abhängigkeiten abgeschlossen sind."
                : "Der Aufgabenstatus konnte nicht geändert werden.");
        }

        reply->deleteLater();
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

void ApiClient::updateTaskContexts(const int id, const std::vector<int> &contextIds, const std::optional<int> goalId) {
    sendChange(
        QString("%1/%2/contexts").arg(PATH_TASKS).arg(id), "PUT",
        {{"context_ids", contextIdsJson(contextIds)},
         {"goal_id", goalId ? QJsonValue(*goalId) : QJsonValue(QJsonValue::Null)}},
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
            if (const auto id = object["routine_systemtask_id"]; id.isDouble()) {
                entry.routineSystemTaskId = id.toInt();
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

