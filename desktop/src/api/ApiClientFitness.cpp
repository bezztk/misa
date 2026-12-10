#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QUrlQuery>

#include <utility>

namespace {
QHash<int, QString> lookupValues(const QJsonArray &values) {
    QHash<int, QString> result;
    for (const auto &value : values) {
        const auto item = value.toObject();
        result.insert(item["id"].toInt(), item["name"].toString());
    }
    return result;
}

QString planPath(const int id) {
    return QStringLiteral("/workout-plans/%1").arg(id);
}

QString exercisePath(const int planId, const int exerciseId) {
    return planPath(planId) + QStringLiteral("/exercises/%1").arg(exerciseId);
}
}

void ApiClient::getFitnessCatalog(QObject &context, std::function<void(std::optional<FitnessCatalog>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl("/fitness-exercises")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Fitnessübungen laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto object = response.object();
        FitnessCatalog catalog{
            .exercises = {},
            .bodyParts = lookupValues(object["body_parts"].toArray()),
            .equipment = lookupValues(object["equipment"].toArray()),
            .muscles = lookupValues(object["muscles"].toArray()),
        };
        for (const auto &value : object["exercises"].toArray()) {
            const auto card = value.toObject();
            QList<int> secondaryMuscles;
            for (const auto &id : card["secondary_muscle_ids"].toArray()) {
                secondaryMuscles.append(id.toInt());
            }
            catalog.exercises.push_back({
                .entityId = card["entity_id"].toInt(),
                .name = card["name"].toString(),
                .bodyPartId = card["body_part_id"].toInt(),
                .equipmentId = card["equipment_id"].toInt(),
                .targetId = card["target_id"].toInt(),
                .secondaryMuscleIds = std::move(secondaryMuscles),
                .imageAssetId = card["image_media_asset_id"].toInt(),
            });
        }
        received(std::move(catalog));
    });
}

void ApiClient::getFitnessExercise(const int entityId, QObject &context,
                                  std::function<void(std::optional<FitnessExerciseDetails>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QStringLiteral("/fitness-exercises/%1").arg(entityId))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Übungsdetails laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto object = response.object();
        QStringList steps;
        for (const auto &step : object["instruction_steps"].toArray()) {
            steps.append(step.toString());
        }
        QStringList secondaryMuscles;
        for (const auto &name : object["secondary_muscle_names"].toArray()) {
            secondaryMuscles.append(name.toString());
        }
        received(FitnessExerciseDetails{
            .name = object["name"].toString(),
            .muscleGroupName = object["muscle_group_name"].toString(),
            .targetName = object["target_name"].toString(),
            .secondaryMuscleNames = std::move(secondaryMuscles),
            .gifAssetId = object["gif_media_asset_id"].toInt(),
            .instructionSteps = std::move(steps),
            .mediaTitle = object["media_title"].toString(),
        });
    });
}

void ApiClient::getWorkoutPlans(QObject &context,
                                std::function<void(std::optional<std::vector<WorkoutPlan>>)> received,
                                const int excludeExerciseId) {
    auto url = buildUrl("/workout-plans");
    if (excludeExerciseId != 0) {
        QUrlQuery query;
        query.addQueryItem("exclude_exercise_id", QString::number(excludeExerciseId));
        url.setQuery(query);
    }
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Trainingspläne laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<WorkoutPlan> plans;
        for (const auto &value : response.array()) {
            const auto plan = value.toObject();
            plans.push_back({plan["entity_id"].toInt(), plan["name"].toString(), plan["routine_id"].toInt()});
        }
        received(std::move(plans));
    });
}

void ApiClient::getWorkoutPlanExercises(
    const int planId, QObject &context,
    std::function<void(std::optional<std::vector<WorkoutPlanExercise>>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(planPath(planId) + "/exercises")));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Planübungen laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<WorkoutPlanExercise> exercises;
        for (const auto &value : response.array()) {
            const auto entry = value.toObject();
            exercises.push_back({
                .exerciseId = entry["exercise_id"].toInt(),
                .name = entry["name"].toString(),
                .imageAssetId = entry["image_media_asset_id"].toInt(),
                .position = entry["position"].toInt(),
                .prescription = entry["prescription"].toString(),
                .weightKg = entry["weight_kg"].isDouble()
                    ? std::optional(entry["weight_kg"].toDouble()) : std::nullopt,
            });
        }
        received(std::move(exercises));
    });
}

void ApiClient::createWorkoutPlan(const QString &name) {
    QNetworkRequest request(buildUrl("/workout-plans"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = manager.post(request, QJsonDocument(QJsonObject{{"name", name}}).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Trainingsplan erstellen", response)) {
            emit workoutPlanCreated(response.object()["id"].toInt());
        }
        reply->deleteLater();
    });
}

void ApiClient::renameWorkoutPlan(const int planId, const QString &name) {
    sendChange(planPath(planId), "PUT", {{"name", name}}, &ApiClient::workoutPlansChanged);
}

void ApiClient::deleteWorkoutPlan(const int planId) {
    sendChange(planPath(planId), "DELETE", {}, &ApiClient::workoutPlansChanged);
}

void ApiClient::addWorkoutPlanExercise(const int planId, const int exerciseId) {
    sendChange(exercisePath(planId, exerciseId), "POST", {}, nullptr, [this, planId](const bool saved) {
        if (saved) emit workoutPlanExercisesChanged(planId);
    });
}

void ApiClient::updateWorkoutPlanExercise(const int planId, const WorkoutPlanExercise &exercise,
                                          const int targetPosition) {
    QJsonObject body{
        {"prescription", exercise.prescription},
        {"weight_kg", exercise.weightKg ? QJsonValue(*exercise.weightKg) : QJsonValue(QJsonValue::Null)},
    };
    if (targetPosition > 0) body["position"] = targetPosition;
    sendChange(exercisePath(planId, exercise.exerciseId), "PUT", body, nullptr, [this, planId](const bool saved) {
        if (saved) emit workoutPlanExercisesChanged(planId);
    });
}

void ApiClient::removeWorkoutPlanExercise(const int planId, const int exerciseId) {
    sendChange(exercisePath(planId, exerciseId), "DELETE", {}, nullptr, [this, planId](const bool saved) {
        if (saved) emit workoutPlanExercisesChanged(planId);
    });
}
