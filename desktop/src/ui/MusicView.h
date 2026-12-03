#ifndef DESKTOP_MUSICVIEW_H
#define DESKTOP_MUSICVIEW_H

#include "../models/Track.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QHash>
#include <QList>
#include <QMediaPlayer>
#include <QPointer>
#include <QWidget>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QNetworkReply;
class QSlider;
class QStackedLayout;
class QToolButton;

class MusicView final : public QWidget {
public:
    explicit MusicView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void openImportDialog();
    void openCreateGenreDialog();

private:
    QWidget *createPlayerBar();
    void renderTracks(bool resetPlaybackOrder = false);
    void renderPlaybackOrder();
    void playTrack(const QListWidgetItem &item);
    void clearPlayback();
    void showTrackMenu(const QPoint &position);
    void openTrackInformation(int id);
    void togglePlayback();
    void playAdjacentTrack(int offset);
    int activeTrackId() const;
    void updatePlayerControls();
    void updateTimeline();
    void showTime(qint64 position);

    ApiClient &apiClient;
    QStackedLayout *libraryStack;
    QLineEdit *search;
    QComboBox *ratingFilter;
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
    QPointer<QNetworkReply> audioRequest;
    int currentTrackId = 0;
    quint64 audioRevision = 0;
    quint64 loadRevision = 0;
    quint64 trackDetailsRevision = 0;
};

#endif // DESKTOP_MUSICVIEW_H
