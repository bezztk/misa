#pragma once

#include <QPixmap>
#include <QUrl>
#include <QWidget>

class QAudioOutput;
class QCloseEvent;
class QDialog;
class QFrame;
class QHideEvent;
class QImage;
class QLabel;
class QMediaPlayer;
class QResizeEvent;
class QSlider;
class QToolButton;
class QVideoFrame;
template <typename T> class QFutureWatcher;

class VideoPlayer final : public QWidget {
public:
    explicit VideoPlayer(QWidget *parent = nullptr);

    void setSource(const QUrl &url, const QString &title = {}, const QPixmap &thumbnail = {},
                   const QSize &videoSize = {});
    QSize sizeHint() const override;
    int heightForWidth(int width) const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    class Surface;

    void extractThumbnail(const QUrl &url);
    void storeThumbnail(const QVideoFrame &frame);
    void releaseThumbnailPlayer();
    void updateVideoSize(const QSize &size);
    void togglePlayback();
    void updateTime();
    void updateOverlays(bool hovered);
    void toggleFullscreen();

    Surface *surface;
    QMediaPlayer *player;
    QAudioOutput *audio;
    QMediaPlayer *thumbnailPlayer = nullptr;
    QFutureWatcher<QImage> *thumbnailConversion = nullptr;
    QDialog *fullscreen = nullptr;
    QToolButton *start;
    QLabel *heading;
    QLabel *status;
    QWidget *controls;
    QToolButton *play;
    QSlider *seek;
    QLabel *time;
    QFrame *speedPopup;
    QFrame *volumePopup;
    QToolButton *expand;
    bool started = false;
    bool clickedVideo = false;
};
