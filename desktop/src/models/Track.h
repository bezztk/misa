#ifndef DESKTOP_TRACK_H
#define DESKTOP_TRACK_H

#include <QPixmap>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

struct TrackListItem {
    int id;
    QString title;
    int durationSeconds;
    std::optional<int> ratingId;
    bool needsReview;
    QString channelName;
    QStringList genres;
    QPixmap thumbnail;
};

struct TrackOption {
    int id;
    QString title;
};

struct MusicGenre {
    int id;
    QString name;
    std::optional<int> parentId;
    bool isParent;
};

struct TrackEditFields {
    QString title;
    std::optional<int> ratingId;
    int genreClassificationRatingId;
    std::optional<int> languageId;
    std::optional<int> variantId;
    std::optional<int> parentTrackId;
    bool needsReview;
    std::vector<int> genreIds;
};

struct TrackEditDetails {
    TrackEditFields fields;
    QString originalTitle;
    QString youtubeId;
    QString channelName;
    QString channelUrl;
    qint64 playCount;
    qint64 listeningDurationMs;
    std::vector<TrackOption> ratings;
    std::vector<TrackOption> genreClassificationRatings;
    std::vector<TrackOption> languages;
    std::vector<TrackOption> variants;
    std::vector<TrackOption> parentTracks;
    std::vector<MusicGenre> genres;
};

#endif // DESKTOP_TRACK_H
