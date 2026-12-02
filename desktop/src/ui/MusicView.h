#ifndef DESKTOP_MUSICVIEW_H
#define DESKTOP_MUSICVIEW_H

#include <QAudioOutput>
#include <QBuffer>
#include <QMediaPlayer>
#include <QPointer>
#include <QWidget>

class ApiClient;
class QLabel;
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
    void playTrack(const QListWidgetItem &item);
    void clearPlayback();
    void showTrackMenu(const QPoint &position);
    void togglePlayback();
    void playAdjacentTrack(int offset);
    int currentTrackRow() const;
    void updatePlayerControls();
    void updateTimeline();
    void showTime(qint64 position);

    ApiClient &apiClient;
    QListWidget *list;
    QLabel *trackTitle;
    QLabel *trackTime;
    QSlider *positionSlider;
    QToolButton *previousButton;
    QToolButton *playButton;
    QToolButton *nextButton;
    QBuffer audioBuffer;
    QAudioOutput audioOutput;
    QMediaPlayer player;
    QPointer<QNetworkReply> audioRequest;
    int currentTrackId = 0;
    quint64 audioRevision = 0;
    quint64 loadRevision = 0;
};

#endif // DESKTOP_MUSICVIEW_H
