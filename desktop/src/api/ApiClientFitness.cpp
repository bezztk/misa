#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>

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
        received(FitnessExerciseDetails{
            .name = object["name"].toString(),
            .muscleGroupId = object["muscle_group_id"].toInt(),
            .gifAssetId = object["gif_media_asset_id"].toInt(),
            .instructionSteps = std::move(steps),
            .mediaTitle = object["media_title"].toString(),
        });
    });
}
