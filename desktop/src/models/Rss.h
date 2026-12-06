#ifndef DESKTOP_RSS_H
#define DESKTOP_RSS_H

#include <QByteArray>
#include <QDateTime>
#include <QString>

#include <optional>

struct RssFeed {
    int id;
    QString url;
    QString title;
    bool titleIsCustom;
    std::optional<QDateTime> lastFetchedAt;
    bool enabled;
    bool isHidden;
    QByteArray favicon;
};

struct RssEntry {
    int id;
    int feedId;
    QString feedTitle;
    bool feedTitleIsCustom;
    QString externalId;
    QString title;
    QString url;
    QString summary;
    std::optional<QDateTime> publishedAt;
    bool isRead;
    bool isBookmarked;
};

#endif // DESKTOP_RSS_H
