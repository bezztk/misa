#ifndef DESKTOP_TRACK_H
#define DESKTOP_TRACK_H

#include <QString>

#include <optional>
#include <vector>

struct TrackListItem {
    int id;
    QString title;
};

struct TrackEditFields {
    QString title;
    std::optional<int> ratingId;
    bool needsReview;
    std::vector<int> genreIds;
};

struct TrackEditDetails {
    TrackEditFields fields;
    QString originalTitle;
    QString uploadDate;
    QString channelUrl;
    std::optional<qint64> viewCount;
    std::optional<qint64> likeCount;
    std::vector<TrackListItem> ratings;
    std::vector<TrackListItem> genres;
};

#endif // DESKTOP_TRACK_H
