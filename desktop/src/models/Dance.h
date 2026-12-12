#ifndef DESKTOP_DANCE_H
#define DESKTOP_DANCE_H

#include <QSize>
#include <QString>

#include <optional>
#include <vector>

struct DanceGenre {
    int id;
    QString name;
};

struct DanceMasteryLevel {
    int id;
    QString name;
};

struct DanceFields {
    QString name;
    bool isFavorite;
    std::optional<int> currentLevelId;
    std::optional<int> targetLevelId;
    std::optional<QString> notes;
};

struct DanceCard {
    int entityId;
    int genreId;
    QString danceTypeCode;
    int thumbnailAssetId;
    bool hasDanceThumbnail;
    DanceFields fields;
};

struct DanceVideo {
    QString camera;
    int assetId;
    QSize size;
    qint64 durationMs;
};

struct DanceTempo {
    int bpm;
    std::vector<DanceVideo> videos;
};

struct DanceDetails {
    int entityId;
    DanceFields fields;
    std::vector<DanceTempo> tempos;
};

#endif // DESKTOP_DANCE_H
