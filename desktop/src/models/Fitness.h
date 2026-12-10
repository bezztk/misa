#pragma once

#include <QHash>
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
