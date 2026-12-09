#ifndef DESKTOP_DANCE_H
#define DESKTOP_DANCE_H

#include <QSize>
#include <QString>

#include <vector>

struct DanceGenre {
    int id;
    QString name;
};

struct DanceCard {
    int id;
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
    QString name;
    std::vector<DanceTempo> tempos;
};

#endif // DESKTOP_DANCE_H
