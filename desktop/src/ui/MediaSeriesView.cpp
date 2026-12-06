#include "MediaSeriesView.h"
#include "Theme.h"

#include "../api/ApiClient.h"
#include "MediaImages.h"
#include "MediaUi.h"
#include "resources/Icons.h"

#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QProgressBar>
#include <QStyle>

#include <algorithm>

namespace {
QProgressBar *progressBar(QWidget *parent) {
    auto *bar = new QProgressBar(parent);
    bar->setRange(0, 100);
    bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    return bar;
}

class MediaEpisodeRow final : public QFrame {
public:
    MediaEpisodeRow(ApiClient &apiClient, const Media &media, const MediaSeason &season,
                    const MediaEpisode &episode, QWidget *parent)
        : QFrame(parent), episodeId(episode.id) {
        setObjectName("mediaEpisode");
        setAttribute(Qt::WA_Hover);
        auto *layout = new QHBoxLayout(this);
        const int padding = Theme::metric("spaceSm");
        layout->setContentsMargins(padding, padding, padding, padding);
        layout->setSpacing(Theme::metric("spaceMd"));
        picture = new MediaImage(this);
        picture->setFixedSize(96, 54);
        const QString imageName = QString("seasons/%1/episodes/%2/still").arg(season.number).arg(episode.number);
        const QString file = mediaImageFile(mediaImagePath(media, imageName, episode.stillPath));
        if (QFileInfo(file).isFile()) {
            picture->setFile(file, QSize(400, 225));
            picture->setAccessibleName(QString("Episodenbild zu %1 vergrößern").arg(episode.title));
            picture->enableExpandHover();
            connect(picture, &MediaImage::clicked, this, [this, file] { showMediaImage(this, file); });
        } else {
            picture->setFocusPolicy(Qt::NoFocus);
            picture->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        layout->addWidget(picture, 0, Qt::AlignTop);

        auto *details = new QWidget(this);
        auto *text = new QVBoxLayout(details);
        text->setContentsMargins(0, 0, 0, 0);
        text->setSpacing(Theme::metric("spaceXs"));
        layout->addWidget(details, 1);
        auto *heading = new QHBoxLayout();
        heading->setSpacing(Theme::metric("spaceSm"));
        auto *number = new QLabel(QString("E%1").arg(episode.number, 2, 10, QChar('0')), details);
        number->setObjectName("mediaEpisodeNumber");
        heading->addWidget(number, 0, Qt::AlignTop);
        auto *titleLabel = mediaText(episode.title, details);
        titleLabel->setObjectName("mediaEpisodeTitle");
        heading->addWidget(titleLabel, 1);
        markWatched = new QToolButton(details);
        markWatched->setObjectName("mediaEpisodeWatchedButton");
        markWatched->setCheckable(true);
        markWatched->setFocusPolicy(Qt::StrongFocus);
        markWatched->setFixedSize(30, 30);
        markWatched->setIconSize(QSize(16, 16));
        markWatched->setCursor(Qt::PointingHandCursor);
        watchButtonOpacity = new QGraphicsOpacityEffect(markWatched);
        markWatched->setGraphicsEffect(watchButtonOpacity);
        markWatched->installEventFilter(this);
        heading->addWidget(markWatched, 0, Qt::AlignTop);
        text->addLayout(heading);
        QStringList facts;
        if (episode.runtimeMinutes) {
            facts.append(QString("%1 Min.").arg(*episode.runtimeMinutes));
        }
        if (episode.releaseDate.isValid()) {
            facts.append(episode.releaseDate.toString("dd.MM.yyyy"));
        }
        if (!facts.isEmpty()) {
            auto *factsLabel = mediaText(facts.join(" · "), details);
            factsLabel->setObjectName("mediaEpisodeFacts");
            text->addWidget(factsLabel);
        }
        auto *description = new MediaDescription(260, details);
        description->setObjectName("mediaEpisodeDescription");
        description->setText(episode.description);
        text->addWidget(description);
        watchedAt = mediaText({}, details);
        watchedAt->setObjectName("mediaWatchedAt");
        text->addWidget(watchedAt);
        text->addStretch(1);
        setWatchState(episode);

        connect(markWatched, &QToolButton::clicked, this,
                [this, &apiClient, mediaId = media.entityId, seasonId = season.id](const bool watched) {
                    markWatched->setChecked(isWatched);
                    if (requestId == 0) {
                        requestId = apiClient.updateMediaEpisodeWatched(mediaId, seasonId, episodeId, watched);
                    }
                });
        connect(&apiClient, &ApiClient::mediaWatchedUpdateFinished, this,
                [this](const int id, int, int, const bool successful) {
                    if (id != requestId) {
                        return;
                    }
                    requestId = 0;
                    if (successful) {
                        isWatched = !isWatched;
                        updateWatchButton();
                        watchedAt->hide();
                    } else {
                        updateWatchButtonVisibility(underMouse(), markWatched->hasFocus());
                    }
                });
    }

    int id() const { return episodeId; }

    void setWatchState(const MediaEpisode &episode) {
        if (requestId != 0) {
            return;
        }
        isWatched = episode.isWatched;
        updateWatchButton();
        watchedAt->setVisible(isWatched && episode.watchedAt.isValid());
        watchedAt->setText(QString("Gesehen am %1")
            .arg(episode.watchedAt.toLocalTime().toString("dd.MM.yyyy 'um' HH:mm")));
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QFrame::resizeEvent(event);
        const int imageWidth = width() < 420 ? 96 : width() < 570 ? 128 : width() < 740 ? 176 : 200;
        picture->setFixedSize(imageWidth, imageWidth * 9 / 16);
    }

    void enterEvent(QEnterEvent *event) override {
        QFrame::enterEvent(event);
        updateWatchButtonVisibility(true, markWatched->hasFocus());
    }

    void leaveEvent(QEvent *event) override {
        QFrame::leaveEvent(event);
        updateWatchButtonVisibility(false, markWatched->hasFocus());
    }

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == markWatched && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
            updateWatchButtonVisibility(underMouse(), event->type() == QEvent::FocusIn);
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    void updateWatchButton() {
        const QString label = isWatched ? QStringLiteral("Markierung als gesehen aufheben")
                                        : QStringLiteral("Als gesehen markieren");
        if (property("watched").toBool() != isWatched) {
            setProperty("watched", isWatched);
            style()->unpolish(this);
            style()->polish(this);
            update();
        }
        markWatched->setChecked(isWatched);
        markWatched->setIcon(Icons::get(Icons::Check, Theme::color(isWatched ? "mediaCompleted" : "textSecondary")));
        markWatched->setAccessibleName(label);
        markWatched->setToolTip(label);
        updateWatchButtonVisibility(underMouse(), markWatched->hasFocus());
    }

    void updateWatchButtonVisibility(const bool hovered, const bool focused) {
        watchButtonOpacity->setOpacity(isWatched || hovered || focused || requestId != 0 ? 1 : 0);
    }

    int episodeId;
    bool isWatched = false;
    int requestId = 0;
    MediaImage *picture;
    QToolButton *markWatched;
    QGraphicsOpacityEffect *watchButtonOpacity;
    QLabel *watchedAt;
};
}

class MediaSeasonCard final : public QFrame {
public:
    MediaSeasonCard(ApiClient &apiClient, const Media &media, const MediaSeason &season,
                    const bool separated, QWidget *parent)
        : QFrame(parent), season(season) {
        setObjectName("mediaSeason");
        setProperty("separated", separated);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, Theme::metric("spaceSm"), 0, Theme::metric("spaceSm"));
        layout->setSpacing(Theme::metric("spaceSm"));

        headerWidget = new QWidget(this);
        auto *header = new QHBoxLayout(headerWidget);
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(Theme::metric("spaceMd"));
        auto *poster = new MediaImage(headerWidget);
        poster->setFixedSize(56, 84);
        poster->setFocusPolicy(Qt::NoFocus);
        poster->setAttribute(Qt::WA_TransparentForMouseEvents);
        const QString posterName = QString("seasons/%1/poster").arg(season.number);
        poster->setFile(mediaImageFile(mediaImagePath(media, posterName, season.posterPath)),
                        QSize(128, 192));
        header->addWidget(poster, 0, Qt::AlignTop);

        auto *details = new QWidget(headerWidget);
        auto *text = new QVBoxLayout(details);
        text->setContentsMargins(0, 0, 0, 0);
        text->setSpacing(Theme::metric("spaceXs"));
        const QString name = season.number == 0 ? QStringLiteral("Sonderfolgen")
                                                : QString("Staffel %1").arg(season.number);
        auto *heading = new QHBoxLayout();
        heading->setSpacing(Theme::metric("spaceSm"));
        auto *seasonFacts = new QVBoxLayout();
        seasonFacts->setSpacing(Theme::metric("spaceTight"));
        auto *nameLabel = mediaText(name, details);
        nameLabel->setObjectName("mediaSeasonTitle");
        seasonFacts->addWidget(nameLabel);
        if (season.releaseDate.isValid()) {
            auto *date = mediaText(season.releaseDate.toString("dd.MM.yyyy"), details);
            date->setObjectName("mediaFieldLabel");
            seasonFacts->addWidget(date);
        }
        heading->addLayout(seasonFacts, 1);
        progress = progressBar(details);
        progress->setObjectName("mediaSeasonProgress");
        progress->setFixedWidth(84);
        progress->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        progress->setAccessibleName("Fortschritt · " + name);
        heading->addWidget(progress, 0, Qt::AlignVCenter);
        markWatched = new QToolButton(details);
        markWatched->setObjectName("mediaSeasonMarkWatched");
        markWatched->setFocusPolicy(Qt::StrongFocus);
        markWatched->setFixedSize(30, 30);
        markWatched->setIconSize(QSize(16, 16));
        markWatched->setCursor(Qt::PointingHandCursor);
        markOpacity = new QGraphicsOpacityEffect(markWatched);
        markWatched->setGraphicsEffect(markOpacity);
        heading->addWidget(markWatched, 0, Qt::AlignVCenter);
        headerWidget->installEventFilter(this);
        markWatched->installEventFilter(this);
        toggle = new QToolButton(details);
        toggle->setObjectName("mediaSeasonToggle");
        toggle->setAccessibleName(name + " ein- oder ausklappen");
        toggle->setCheckable(true);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setFixedSize(30, 30);
        toggle->setCursor(Qt::PointingHandCursor);
        heading->addWidget(toggle, 0, Qt::AlignVCenter);
        text->addLayout(heading);
        auto *description = new MediaDescription(300, details);
        description->setText(season.description);
        text->addWidget(description);
        header->addWidget(details, 1, Qt::AlignTop);
        layout->addWidget(headerWidget);

        auto *episodes = new QWidget(this);
        episodeLayout = new QVBoxLayout(episodes);
        episodeLayout->setContentsMargins(Theme::metric("spaceXl"), 0, 0, 0);
        episodeLayout->setSpacing(Theme::metric("spaceXs"));
        episodeNotice = mediaText({}, episodes);
        episodeNotice->setObjectName("mediaMutedText");
        episodeLayout->addWidget(episodeNotice);
        layout->addWidget(episodes);
        episodes->hide();
        connect(toggle, &QToolButton::toggled, this, [this, episodes](const bool open) {
            toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            episodes->setVisible(open);
        });
        connect(markWatched, &QToolButton::clicked, this, [this, &apiClient, mediaId = media.entityId] {
            markRequestId = apiClient.markMediaSeasonWatched(mediaId, this->season.id);
            markWatched->setEnabled(false);
            updateMarkVisibility();
        });
        setCounts(season);
    }

    void setCounts(const MediaSeason &updated) {
        season.episodeCount = updated.episodeCount;
        season.watchedEpisodeCount = updated.watchedEpisodeCount;
        progress->setVisible(season.episodeCount > 0);
        progress->setRange(0, season.episodeCount);
        progress->setValue(season.watchedEpisodeCount);
        progress->setFormat("%v / %m");
        progress->setToolTip(QString("%1 von %2 Episoden gesehen")
            .arg(season.watchedEpisodeCount).arg(season.episodeCount));
        const bool completed = isComplete();
        auto icon = Icons::get(completed ? Icons::Check : Icons::Checklist,
            Theme::color(completed ? "mediaCompleted" : "textSecondary"));
        if (completed) {
            icon.addPixmap(icon.pixmap(markWatched->iconSize()), QIcon::Disabled);
        }
        markWatched->setIcon(icon);
        const QString label = completed ? "Staffel vollständig gesehen" : "Staffel als gesehen markieren";
        markWatched->setAccessibleName(label);
        markWatched->setToolTip(completed ? "Vollständig gesehen" : "Als gesehen markieren");
        markWatched->setEnabled(!completed && markRequestId == 0);
        markWatched->setVisible(season.episodeCount > 0);
        updateMarkVisibility();
    }

    void finishMarkWatched(const int requestId) {
        if (requestId == markRequestId) {
            markRequestId = 0;
            markWatched->setEnabled(!isComplete());
            updateMarkVisibility();
        }
    }

    void showEpisodes(ApiClient &apiClient, const Media &media, const std::vector<MediaEpisode> &episodes) {
        episodesLoaded = true;
        const bool sameEpisodes = episodes.size() == rows.size()
            && std::equal(episodes.begin(), episodes.end(), rows.begin(),
                [](const MediaEpisode &episode, const MediaEpisodeRow *row) {
                    return episode.id == row->id();
                });
        if (sameEpisodes) {
            for (std::size_t index = 0; index < rows.size(); ++index) {
                rows[index]->setWatchState(episodes[index]);
            }
        } else {
            for (MediaEpisodeRow *row : rows) {
                delete row;
            }
            rows.clear();
            for (const MediaEpisode &episode : episodes) {
                auto *row = new MediaEpisodeRow(apiClient, media, season, episode, episodeLayout->parentWidget());
                episodeLayout->addWidget(row);
                rows.push_back(row);
            }
        }
        episodeNotice->setText("Keine Episoden vorhanden.");
        episodeNotice->setVisible(episodes.empty());
    }

    MediaSeason season;
    QToolButton *toggle;
    QLabel *episodeNotice;
    int episodeRequestId = 0;
    bool episodesLoaded = false;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        const auto type = event->type();
        if (watched == headerWidget && (type == QEvent::Enter || type == QEvent::Leave)) {
            updateMarkVisibility(type == QEvent::Enter, markWatched->hasFocus());
        } else if (watched == markWatched && (type == QEvent::FocusIn || type == QEvent::FocusOut)) {
            updateMarkVisibility(headerWidget->underMouse(), type == QEvent::FocusIn);
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    bool isComplete() const {
        return season.episodeCount > 0 && season.watchedEpisodeCount == season.episodeCount;
    }

    void updateMarkVisibility() {
        updateMarkVisibility(headerWidget->underMouse(), markWatched->hasFocus());
    }

    void updateMarkVisibility(const bool hovered, const bool focused) {
        markOpacity->setOpacity(isComplete() || hovered || focused || markRequestId != 0 ? 1 : 0);
    }

    QWidget *headerWidget;
    QToolButton *markWatched;
    QGraphicsOpacityEffect *markOpacity;
    QProgressBar *progress;
    QVBoxLayout *episodeLayout;
    std::vector<MediaEpisodeRow *> rows;
    int markRequestId = 0;
};

MediaSeriesView::MediaSeriesView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    progressPanel = new QWidget(this);
    auto *progressLayout = new QVBoxLayout(progressPanel);
    progressLayout->setContentsMargins(0, 0, 0, 0);
    progressLayout->setSpacing(Theme::metric("spaceXs"));
    progressPanel->setMaximumWidth(440);
    auto *title = mediaText("Serienfortschritt", progressPanel);
    title->setObjectName("mediaFieldLabel");
    progressLayout->addWidget(title);
    progressNotice = mediaText({}, progressPanel);
    progressNotice->setObjectName("mediaMutedText");
    progressLayout->addWidget(progressNotice);
    regularProgress = progressBar(progressPanel);
    regularProgress->setObjectName("mediaRegularProgress");
    regularProgress->setAccessibleName("Fortschritt der regulären Episoden");
    progressLayout->addWidget(regularProgress);

    auto *seasonsTitle = mediaText("Staffeln und Episoden", this);
    seasonsTitle->setObjectName("mediaSectionTitle");
    layout->addWidget(seasonsTitle);
    seasonNotice = mediaText({}, this);
    seasonNotice->setObjectName("mediaMutedText");
    layout->addWidget(seasonNotice);
    seasonLayout = new QVBoxLayout();
    seasonLayout->setSpacing(0);
    layout->addLayout(seasonLayout);

    connect(&apiClient, &ApiClient::mediaSeriesProgressReceived, this,
            [this](const int id, const MediaSeriesProgress &progress) {
                if (id == progressRequestId) {
                    progressRequestId = 0;
                    showProgress(progress);
                }
            });
    connect(&apiClient, &ApiClient::mediaSeasonsReceived, this,
            [this](const int id, const std::vector<MediaSeason> &seasons) {
                if (id == seasonsRequestId) {
                    seasonsRequestId = 0;
                    showSeasons(seasons);
                }
            });
    connect(&apiClient, &ApiClient::mediaEpisodesReceived, this,
            [this](const int id, const std::vector<MediaEpisode> &episodes) {
                for (MediaSeasonCard *card : cards) {
                    if (id == card->episodeRequestId) {
                        card->episodeRequestId = 0;
                        card->showEpisodes(this->apiClient, series, episodes);
                        break;
                    }
                }
            });
    connect(&apiClient, &ApiClient::mediaWatchedUpdateFinished, this,
            [this](const int id, const int entityId, const int seasonId, const bool successful) {
                if (entityId != series.entityId) {
                    return;
                }
                for (MediaSeasonCard *card : cards) {
                    if (card->season.id == seasonId) {
                        card->finishMarkWatched(id);
                        if (successful && (card->episodesLoaded || card->toggle->isChecked())) {
                            loadEpisodes(card);
                        }
                        break;
                    }
                }
                if (successful) {
                    loadProgress();
                }
            });
    connect(&apiClient, &ApiClient::mediaDetailsLoadFailed, this, [this](const int id) {
        if (id == progressRequestId) {
            progressRequestId = 0;
            showProgress({});
            progressNotice->setText("Der Serienfortschritt konnte nicht geladen werden.");
        } else if (id == seasonsRequestId) {
            seasonsRequestId = 0;
            seasonNotice->setText("Staffeln konnten nicht geladen werden.");
            seasonNotice->show();
        } else {
            for (MediaSeasonCard *card : cards) {
                if (id == card->episodeRequestId) {
                    card->episodeRequestId = 0;
                    card->episodeNotice->setText("Episoden konnten nicht geladen werden.");
                    card->episodeNotice->show();
                    break;
                }
            }
        }
    });
    hide();
    progressPanel->hide();
}

void MediaSeriesView::setMedia(const Media &media) {
    series = media;
    seasonsRequestId = 0;
    progressRequestId = 0;
    for (MediaSeasonCard *card : cards) {
        delete card;
    }
    cards.clear();
    setVisible(series.mediaType == "tv");
    progressPanel->setVisible(series.mediaType == "tv");
    if (series.mediaType != "tv") {
        return;
    }
    showProgress({});
    progressNotice->setText("Serienfortschritt wird geladen …");
    seasonNotice->setText("Staffeln werden geladen …");
    seasonNotice->show();
    loadProgress();
}

void MediaSeriesView::loadProgress() {
    progressRequestId = apiClient.getMediaSeriesProgress(series.entityId);
    seasonsRequestId = apiClient.getMediaSeasons(series.entityId);
}

void MediaSeriesView::loadEpisodes(MediaSeasonCard *card) {
    card->episodeRequestId = apiClient.getMediaEpisodes(series.entityId, card->season.id);
    card->episodeNotice->setText("Episoden werden geladen …");
    card->episodeNotice->setVisible(!card->episodesLoaded);
}

void MediaSeriesView::showSeasons(const std::vector<MediaSeason> &seasons) {
    seasonNotice->setText("Keine Staffeln vorhanden.");
    seasonNotice->setVisible(seasons.empty());
    if (!cards.empty()) {
        for (MediaSeasonCard *card : cards) {
            const auto updated = std::find_if(seasons.begin(), seasons.end(), [card](const MediaSeason &season) {
                return season.id == card->season.id;
            });
            if (updated != seasons.end()) {
                card->setCounts(*updated);
            }
        }
        return;
    }

    auto sorted = seasons;
    std::stable_partition(sorted.begin(), sorted.end(), [](const MediaSeason &season) {
        return season.number != 0;
    });
    MediaSeasonCard *firstUnfinished = nullptr;
    for (const MediaSeason &season : sorted) {
        auto *card = new MediaSeasonCard(apiClient, series, season, !cards.empty(), this);
        seasonLayout->addWidget(card);
        cards.push_back(card);
        connect(card->toggle, &QToolButton::toggled, this, [this, card](const bool open) {
            if (open && !card->episodesLoaded && card->episodeRequestId == 0) {
                loadEpisodes(card);
            }
        });
        if (!firstUnfinished && season.number != 0 && season.episodeCount > season.watchedEpisodeCount) {
            firstUnfinished = card;
        }
    }
    if (firstUnfinished) {
        firstUnfinished->toggle->setChecked(true);
    }
}

void MediaSeriesView::showProgress(const MediaSeriesProgress &progress) {
    const auto &regular = progress.regular;
    const auto &specials = progress.specials;
    regularProgress->setVisible(regular.episodeCount > 0);
    regularProgress->setValue(qRound(regular.percentage));
    regularProgress->setFormat(QString("%1 / %2 Episoden · %p %")
        .arg(regular.watchedEpisodeCount).arg(regular.episodeCount));
    const QString tooltip = specials.episodeCount > 0
        ? QString("Sonderfolgen · %1 von %2 gesehen").arg(specials.watchedEpisodeCount).arg(specials.episodeCount)
        : QString();
    progressPanel->setToolTip(tooltip);
    progressNotice->setText("Keine regulären Episoden vorhanden.");
    progressNotice->setVisible(regular.episodeCount == 0);
}
