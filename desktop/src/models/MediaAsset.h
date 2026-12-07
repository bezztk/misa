#pragma once

#include <QDate>
#include <QPixmap>
#include <QString>

#include <vector>

enum class MediaAssetFilter { All, Favorites, Unassigned, Album, Icons };

struct MediaAsset {
    int id;
    int albumId;
    QString filename;
    QString mimeType;
    QString mediaType;
    qint64 durationMs;
    bool favorite;
    QDate addedDate;
    QPixmap icon;

    bool isVideo() const { return mediaType == "video"; }
    bool isIcon() const { return mediaType == "icon"; }
};

struct MediaAssetPage {
    std::vector<MediaAsset> assets;
    int next = 0;
};

struct MediaAlbum {
    int id;
    QString name;
};
