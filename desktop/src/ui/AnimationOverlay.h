#ifndef DESKTOP_ANIMATIONOVERLAY_H
#define DESKTOP_ANIMATIONOVERLAY_H

#include <QImage>
#include <QImageReader>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <functional>

class AnimationOverlay final : public QWidget {
    Q_OBJECT

public:
    struct Options {
        QStringList files;
        QSize maximumSize;
        std::function<QRect(const QRect &anchor, const QRect &host)> placement;
        Qt::Alignment alignment = Qt::AlignHCenter | Qt::AlignBottom;
        qreal speed = 1.0; // Positive playback rate multiplier.
        int playCount = 1; // Total passes, or -1 for continuous playback.
    };

    // The anchor is the host itself or one of its direct children.
    AnimationOverlay(QWidget &host, QWidget &anchor, Options options);
    void play();
    bool isPlaying() const;

signals:
    void finished();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updatePlacement();
    void fitFrame();
    QImage readFirstFrame();
    void advanceFrame();
    void clearPass();
    void finish();

    QPointer<QWidget> anchor;
    Options options;
    QImageReader reader;
    QTimer frameTimer;
    QImage frame;
    QRect availableArea;
    int passesRemaining = 0;
    int framesRead = 0;
    int frameCount = 0;
    int frameDelay = 0;
};

#endif // DESKTOP_ANIMATIONOVERLAY_H
