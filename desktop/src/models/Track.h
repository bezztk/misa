#ifndef DESKTOP_TRACK_H
#define DESKTOP_TRACK_H

#include <QString>

#include <optional>
#include <vector>

struct TrackListItem {
    int id;
    QString title;
    int durationSeconds;
    std::optional<int> ratingId;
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
    bool needsReview;
    std::vector<int> genreIds;
};

struct TrackEditDetails {
    TrackEditFields fields;
    std::vector<TrackOption> ratings;
    std::vector<MusicGenre> genres;
};

#endif // DESKTOP_TRACK_H
