#ifndef DESKTOP_MEDIA_H
#define DESKTOP_MEDIA_H

#include "Tag.h"

#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringList>

#include <optional>

inline constexpr int mediaEntityTypeId = 10;

struct Media {
    int entityId;
    int tmdbId;
    QString mediaType;
    QString title;
    QString originalTitle;
    QString originalLanguage;
    QStringList productionCountries;
    QStringList productionCompanies;
    QStringList networks;
    QDate releaseDate;
    QString posterPath;
    int watchStatusId;
    QString backdropPath;
    QString description;
    QStringList genres;
    std::optional<int> runtimeMinutes;
    std::optional<double> tmdbVoteAverage;
    std::optional<int> tmdbVoteCount;
    QString productionStatus;
    QStringList keywords;
    QString posterUrl;
    QString backdropUrl;
    QString trailerUrl;
    QStringList additionalBackdropPaths;
    int seasonCount;
    int episodeCount;
    int watchCount;
    QDateTime completedAt;
    QDateTime lastSyncedAt;
    QString personalNotes;
    AssignedTags tags;

    QString displayTitle() const {
        if (!title.isEmpty()) {
            return title;
        }
        return originalTitle.isEmpty() ? QStringLiteral("Ohne Titel") : originalTitle;
    }
};

struct MediaSeason {
    int id;
    int number;
    QString title;
    QString description;
    QString posterPath;
    QDate releaseDate;
    int episodeCount;
    int watchedEpisodeCount;
};

struct MediaEpisode {
    int id;
    int number;
    QString title;
    QString description;
    QString stillPath;
    std::optional<int> runtimeMinutes;
    QDate releaseDate;
    bool isWatched;
    QDateTime watchedAt;
};

struct MediaEpisodeProgress {
    int episodeCount;
    int watchedEpisodeCount;
    double percentage;
};

struct MediaSeriesProgress {
    MediaEpisodeProgress regular;
    MediaEpisodeProgress specials;
};

#endif // DESKTOP_MEDIA_H
