#pragma once

#include <QHash>
#include <QDateTime>
#include <QList>
#include <QStringList>

#include <optional>
#include <vector>

struct FitnessExerciseCard {
    int entityId;
    QString name;
    int bodyPartId;
    int equipmentId;
    int targetId;
    QList<int> secondaryMuscleIds;
    int imageAssetId;
};

struct FitnessCatalog {
    std::vector<FitnessExerciseCard> exercises;
    QHash<int, QString> bodyParts;
    QHash<int, QString> equipment;
    QHash<int, QString> muscles;
};

struct WorkoutPlan {
    int entityId;
    QString name;
    int routineId;
};

struct WorkoutPlanExercise {
    int exerciseId;
    QString name;
    int imageAssetId;
    int position;
    QString prescription;
    std::optional<double> weightKg;
};

struct FitnessExerciseDetails {
    QString name;
    QString muscleGroupName;
    QString targetName;
    QStringList secondaryMuscleNames;
    int gifAssetId;
    QStringList instructionSteps;
    QString mediaTitle;
};

struct BodyMeasurement {
    int id = 0;
    QDateTime measuredAt;
    std::optional<double> weightKg;
    std::optional<double> heightCm;
    std::optional<double> neckCm;
    std::optional<double> shoulderCm;
    std::optional<double> chestCm;
    std::optional<double> waistCm;
    std::optional<double> hipCm;
    std::optional<double> upperArmFlexedCm;
    std::optional<double> upperArmRelaxedCm;
    std::optional<double> forearmCm;
    std::optional<double> thighCm;
    std::optional<double> calfCm;
};
