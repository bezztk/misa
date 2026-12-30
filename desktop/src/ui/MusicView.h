#ifndef DESKTOP_MUSICVIEW_H
#define DESKTOP_MUSICVIEW_H

#include "ViewTemplate.h"
#include "../models/Track.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QMediaPlayer>
#include <QPointer>
#include <QTimer>

class ApiClient;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QNetworkReply;
class QPushButton;
class QSlider;
class QToolButton;

class MusicView final : public ViewTemplate {
public:
    explicit MusicView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void prepareToClose();

private:
    class LibraryContent;
    enum class QueueAction { PlayNext, MoveUp, MoveDown, Remove };

    void openImportDialog();
    void openCreateGenreDialog();
    QWidget *createPlayerBar();
    void renderTracks(bool resetPlaybackOrder = false);
    void renderPlaybackOrder();
    void playTrack(const QListWidgetItem &item);
    void clearPlayback();
    void seekPlayback(qint64 position);
    void startPlaybackSession();
    void startPlaybackSegment();
    void syncPlaybackSegment(qint64 position, bool ended);
    void finishPlaybackSession(bool isCompleted);
    QString playbackTimestamp() const;
    void showTrackMenu(const QPoint &position);
    void changePlaybackOrder(int id, QueueAction action);
    void confirmTrackDeletion(int id, const QString &title);
    void openTrackInformation(int id);
    void togglePlayback();
    void playAdjacentTrack(int offset);
    int activeTrackId() const;
    void updateActiveTrackAppearance();
    void updatePlayerControls();
    void updateTimeline();
    void showTime(qint64 position);

    ApiClient &apiClient;
    QComboBox *ratingFilter;
    QComboBox *genreFilter;
    QPushButton *classificationFilter;
    LibraryContent *libraryContent;
    QLabel *trackCount;
    QListWidget *list;
    QLabel *trackTitle;
    QLabel *trackTime;
    QSlider *positionSlider;
    QToolButton *previousButton;
    QToolButton *playButton;
    QToolButton *nextButton;
    QToolButton *shuffleButton;
    QHash<int, TrackListItem> tracks;
    QList<int> sortedTrackIds;
    QList<int> shuffledTrackIds;
    QHash<int, QListWidgetItem *> visibleTracks;
    QList<int> matchingTrackIds;
    QList<int> playbackOrder;
    QBuffer audioBuffer;
    QAudioOutput audioOutput;
    QMediaPlayer player;
    QTimer playbackSyncTimer;
    QDateTime playbackClockEpoch;
    QElapsedTimer playbackClock;
    bool hasPlaybackSession = false;
    bool hasPlaybackSegment = false;
    qint64 lastPlaybackPosition = 0;
    QPointer<QNetworkReply> audioRequest;
    int currentTrackId = 0;
    quint64 audioRevision = 0;
    quint64 loadRevision = 0;
    quint64 trackDetailsRevision = 0;
};

#endif // DESKTOP_MUSICVIEW_H
