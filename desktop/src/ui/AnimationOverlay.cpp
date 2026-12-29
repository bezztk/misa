#include "AnimationOverlay.h"

#include <QElapsedTimer>
#include <QEvent>
#include <QPainter>
#include <QStyle>

#include <utility>

AnimationOverlay::AnimationOverlay(QWidget &host, QWidget &anchor, Options options)
    : QWidget(&host), anchor(&anchor), options(std::move(options)) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    hide();

    frameTimer.setSingleShot(true);
    frameTimer.setTimerType(Qt::PreciseTimer);
    connect(&frameTimer, &QTimer::timeout, this, &AnimationOverlay::advanceFrame);

    host.installEventFilter(this);
    if (&anchor != &host) anchor.installEventFilter(this);
}

void AnimationOverlay::play() {
    frameTimer.stop();
    clearPass();
    passesRemaining = options.playCount;
    updatePlacement();
}

bool AnimationOverlay::isPlaying() const {
    return passesRemaining != 0;
}

bool AnimationOverlay::eventFilter(QObject *watched, QEvent *event) {
    if (watched == anchor.data() && event->type() == QEvent::Hide) {
        hide();
    } else if (event->type() == QEvent::Show || event->type() == QEvent::Resize || event->type() == QEvent::Move) {
        updatePlacement();
    }
    return QWidget::eventFilter(watched, event);
}

void AnimationOverlay::hideEvent(QHideEvent *event) {
    frameTimer.stop();
    if (passesRemaining < 0) clearPass();
    QWidget::hideEvent(event);
}

void AnimationOverlay::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(rect(), frame);
}

void AnimationOverlay::updatePlacement() {
    if (!isPlaying() || !anchor || !anchor->isVisible() || window()->isMinimized()) return;

    const auto *host = parentWidget();
    const QRect anchorRect = anchor.data() == host ? host->rect() : anchor->geometry();
    availableArea = options.placement(anchorRect, host->rect()).intersected(host->rect());
    if (availableArea.isEmpty()) {
        hide();
        return;
    }

    if (frame.isNull()) {
        advanceFrame();
        if (!isPlaying()) return;
    } else {
        fitFrame();
        if (!frameTimer.isActive()) frameTimer.start(frameDelay);
    }

    if (isHidden()) {
        raise();
        show();
    }
}

void AnimationOverlay::fitFrame() {
    const auto maximumSize = availableArea.size().boundedTo(options.maximumSize);
    const auto frameSize = frame.size().scaled(maximumSize, Qt::KeepAspectRatio);
    setGeometry(QStyle::alignedRect(Qt::LeftToRight, options.alignment, frameSize, availableArea));
}

QImage AnimationOverlay::readFirstFrame() {
    for (const auto &file : options.files) {
        reader.setFileName(file);
        frameCount = reader.supportsAnimation() ? reader.imageCount() : 0;
        if (frameCount < 2) continue;

        auto firstFrame = reader.read();
        if (!firstFrame.isNull()) return firstFrame;
    }
    return {};
}

void AnimationOverlay::advanceFrame() {
    if (framesRead > 0 && framesRead == frameCount) {
        framesRead = 0;
        if (passesRemaining > 0 && --passesRemaining == 0) {
            finish();
            return;
        }
    }

    QElapsedTimer decodeTime;
    decodeTime.start();
    auto nextFrame = framesRead == 0 ? readFirstFrame() : reader.read();
    if (nextFrame.isNull()) {
        finish();
        return;
    }
    ++framesRead;

    const bool sizeChanged = frame.size() != nextFrame.size();
    frame = std::move(nextFrame);
    if (sizeChanged) fitFrame();
    update();

    frameDelay = qMax(1, qRound(reader.nextImageDelay() / options.speed));
    frameTimer.start(qMax(1, frameDelay - static_cast<int>(decodeTime.elapsed())));
}

void AnimationOverlay::clearPass() {
    reader.setDevice(nullptr);
    frame = {};
    framesRead = 0;
}

void AnimationOverlay::finish() {
    passesRemaining = 0;
    hide();
    clearPass();
    emit finished();
}
