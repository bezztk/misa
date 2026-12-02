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
class QToolButton;

class MusicView final : public QWidget {
public:
    explicit MusicView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void openImportDialog();

private:
    QWidget *createPlayerBar();
    void renderTracks();
    void playTrack(const QListWidgetItem &item, bool startNewOrder = false);
    void clearPlayback();
    void showTrackMenu(const QPoint &position);
    void togglePlayback();
    void playAdjacentTrack(int offset);
    void rebuildPlaybackOrder();
    void updatePlayerControls();
    void updateTimeline();
    void showTime(qint64 position);

    ApiClient &apiClient;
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
    std::vector<TrackListItem> tracks;
    QHash<int, QListWidgetItem *> visibleTracks;
    QList<int> playbackOrder;
    QBuffer audioBuffer;
    QAudioOutput audioOutput;
    QMediaPlayer player;
    QPointer<QNetworkReply> audioRequest;
    int currentTrackId = 0;
    quint64 audioRevision = 0;
    quint64 loadRevision = 0;
};

#endif // DESKTOP_MUSICVIEW_H
