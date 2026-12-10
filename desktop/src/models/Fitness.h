#pragma once

#include <QHash>
#include <QList>
#include <QStringList>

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

struct FitnessExerciseDetails {
    QString name;
    int muscleGroupId;
    int gifAssetId;
    QStringList instructionSteps;
    QString mediaTitle;
};
