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

struct DanceCard {
    int entityId;
    QString name;
    int thumbnailAssetId;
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
    QString name;
    bool isFavorite;
    int currentLevelId;
    std::optional<int> targetLevelId;
    std::optional<QString> notes;
    std::vector<DanceTempo> tempos;
};

#endif // DESKTOP_DANCE_H
