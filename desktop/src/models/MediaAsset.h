#pragma once

#include <QDate>
#include <QString>

#include <vector>

enum class MediaAssetFilter { All, Favorites, Unassigned, Album };

struct MediaAsset {
    int id;
    int albumId;
    QString filename;
    QString mimeType;
    qint64 durationMs;
    bool favorite;
    QDate addedDate;

    bool isVideo() const { return mimeType.startsWith("video/"); }
};

struct MediaAssetPage {
    std::vector<MediaAsset> assets;
    int next = 0;
};

struct MediaAlbum {
    int id;
    QString name;
};
