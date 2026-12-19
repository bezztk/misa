#pragma once

#include <QDate>
#include <QPixmap>
#include <QString>

#include <vector>

enum class MediaAssetFilter { All, Favorites, Unassigned, DanceVideos, BodyProgress, Album, Icons, Artworks };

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
    QString artworkTitle;
    QString title;
    QString sourceUrl;
    QString progressAt;

    bool isVideo() const { return mediaType == "video"; }
    bool isGif() const { return mimeType == "image/gif"; }
    bool isArtwork() const { return !artworkTitle.isEmpty(); }
    const QString &displayName() const {
        if (!title.isEmpty()) return title;
        return isArtwork() ? artworkTitle : filename;
    }
};

struct MediaAssetImport {
    QString title;
    QString sourceUrl;
    int albumId = 0;
    bool favorite = false;
    bool icon = false;
    bool bodyProgress = false;
};

struct MediaAssetPage {
    std::vector<MediaAsset> assets;
    int next = 0;
};

struct MediaAlbum {
    int id;
    QString name;
    bool isSystem;
    QString systemKey;
};
