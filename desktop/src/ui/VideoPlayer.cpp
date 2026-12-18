#include "VideoPlayer.h"

#include "DialogUtils.h"
#include "Theme.h"
#include "VolumePopup.h"
#include "resources/Icons.h"

#include <QAudioOutput>
#include <QCursor>
#include <QDialog>
#include <QFrame>
#include <QFutureWatcher>
#include <QLabel>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QMouseEvent>
#include <QPainter>
#include <QProxyStyle>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtConcurrentRun>
#include <QtMath>

#include <utility>

namespace {
constexpr QSize thumbnailLimit{1280, 720};
constexpr QSize defaultVideoSize{16, 9};
constexpr int timelineSteps = 10000;

QRect centeredRect(const QSize &size, const QRect &bounds) {
    QRect result(QPoint(), size);
    result.moveCenter(bounds.center());
    return result;
}

QSize videoFrameSize(const QVideoFrame &frame) {
    const auto format = frame.surfaceFormat();
    QSize size = format.viewport().size();
    if (size.isEmpty()) size = frame.size();
    const int rotation = int(format.rotation()) + int(frame.rotation());
    if (rotation % 180 != 0) size.transpose();
    return size;
}

QString videoTime(qint64 milliseconds, bool showHours) {
    const auto seconds = milliseconds / 1000;
    const QString time = QStringLiteral("%1:%2").arg(seconds / 60 % 60, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    return showHours ? QString::number(seconds / 3600) + ':' + time : time;
}

void setButton(QToolButton &button, const Icons::Resource &icon, const QString &label) {
    button.setIcon(Icons::get(icon));
    button.setToolTip(label);
    button.setAccessibleName(label);
}

QToolButton *makeButton(QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setIconSize(Theme::iconSize("iconAction"));
    button->setFixedSize(24, 24);
    return button;
}

class SliderStyle final : public QProxyStyle {
public:
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *data) const override {
        if (hint == SH_Slider_AbsoluteSetButtons) return Qt::LeftButton;
        if (hint == SH_Slider_PageSetButtons) return Qt::NoButton;
        return QProxyStyle::styleHint(hint, option, widget, data);
    }
};

QSlider *makeSlider(QWidget *parent, const QString &name, int maximum) {
    auto *slider = new QSlider(Qt::Horizontal, parent);
    auto *style = new SliderStyle;
    style->setParent(slider);
    slider->setStyle(style);
    slider->setRange(0, maximum);
    slider->setMinimumWidth(24);
    slider->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    slider->setCursor(Qt::ArrowCursor);
    slider->setAccessibleName(name);
    return slider;
}
}

class VideoPlayer::Surface final : public QWidget {
public:
    explicit Surface(QWidget *parent) : QWidget(parent) {
        setAttribute(Qt::WA_Hover);
        setMouseTracking(true);
    }

    QRect videoRect() const {
        return centeredRect(videoSize.scaled(size(), Qt::KeepAspectRatio), rect());
    }

    bool mouseOverVideo() const {
        return underMouse() && videoRect().contains(mapFromGlobal(QCursor::pos()));
    }

    QSize videoSize = defaultVideoSize;
    QImage poster;
    QVideoFrame frame;
    bool shadePoster = true;

protected:
    void paintEvent(QPaintEvent *) override {
        const QRect area = videoRect();
        QPainter painter(this);
        painter.setClipRect(area);
        const auto background = Theme::color("surfaceInput");
        painter.fillRect(area, background);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        if (frame.isValid()) {
            frame.paint(&painter, area, {.backgroundColor = background});
        } else if (!poster.isNull()) {
            painter.drawImage(centeredRect(poster.size().scaled(area.size(), Qt::KeepAspectRatio), area), poster);
        }
        if (shadePoster) {
            auto shade = Theme::color("mediaScrim");
            shade.setAlpha(shade.alpha() / 2);
            painter.fillRect(area, shade);
        }
    }
};

VideoPlayer::VideoPlayer(QWidget *parent)
    : QWidget(parent), surface(new Surface(this)), player(new QMediaPlayer(this)),
      audio(new QAudioOutput(this)), start(makeButton(surface)), heading(new QLabel(surface)),
      status(new QLabel(surface)), controls(new QWidget(surface)), play(makeButton(controls)),
      seek(makeSlider(controls, tr("Wiedergabeposition"), timelineSteps)), time(new QLabel(controls)),
      expand(makeButton(controls)) {
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    surface->setGeometry(rect());

    start->setObjectName("videoStart");
    start->setFixedSize(56, 44);
    start->setIconSize(Theme::iconSize("iconNavigation"));
    setButton(*start, Icons::Play, tr("Wiedergabe"));
    heading->setObjectName("videoHeading");
    heading->setTextFormat(Qt::PlainText);
    heading->setAttribute(Qt::WA_TransparentForMouseEvents);
    heading->setMargin(Theme::metric("spaceSm"));
    status->setObjectName("videoStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setAlignment(Qt::AlignCenter);
    status->setMargin(Theme::metric("spaceSm"));

    controls->setObjectName("videoControls");
    controls->setAttribute(Qt::WA_StyledBackground);
    controls->setAttribute(Qt::WA_NoMousePropagation);
    const int inset = Theme::metric("spaceXs");
    auto *controlLayout = new QVBoxLayout(controls);
    controlLayout->setSizeConstraint(QLayout::SetNoConstraint);
    controlLayout->setContentsMargins(0, 0, 0, 0);
    controlLayout->setSpacing(0);
    seek->setFixedHeight(Theme::metric("spaceLg"));
    seek->setTracking(false);
    controlLayout->addWidget(seek);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(inset, 0, inset, 0);
    row->setSpacing(inset);
    row->addWidget(play);
    row->addWidget(time);
    row->addStretch();
    auto *repeat = makeButton(controls);
    row->addWidget(repeat);
    auto *speed = new QToolButton(controls);
    speed->setFixedSize(44, 24);
    speed->setToolButtonStyle(Qt::ToolButtonTextOnly);
    row->addWidget(speed);
    auto *volume = makeButton(controls);
    row->addWidget(volume);
    row->addWidget(expand);
    controlLayout->addLayout(row);
    setButton(*play, Icons::Play, tr("Wiedergabe"));
    repeat->setCheckable(true);
    repeat->setAccessibleName(tr("Wiederholen"));
    repeat->setToolTip(tr("Wiederholen"));
    const auto repeatIcon = style()->standardIcon(QStyle::SP_BrowserReload).pixmap(repeat->iconSize());
    repeat->setIcon(Icons::tinted(repeatIcon, Theme::color("iconDefault")));
    connect(repeat, &QToolButton::toggled, this, [this, repeat, repeatIcon](bool enabled) {
        player->setLoops(enabled ? QMediaPlayer::Infinite : QMediaPlayer::Once);
        repeat->setIcon(Icons::tinted(repeatIcon, Theme::color(enabled ? "accent" : "iconDefault")));
    });
    speed->setText(QStringLiteral("1.0×"));
    speed->setToolTip(tr("Wiedergabegeschwindigkeit"));
    speed->setAccessibleName(tr("Wiedergabegeschwindigkeit"));
    speedPopup = new QFrame(speed, Qt::Popup | Qt::FramelessWindowHint);
    speedPopup->setObjectName("videoSpeedPopup");
    auto *speedLayout = new QVBoxLayout(speedPopup);
    const int padding = Theme::metric("spaceSm");
    speedLayout->setContentsMargins(padding, padding, padding, padding);
    auto *speedSlider = makeSlider(speedPopup, tr("Wiedergabegeschwindigkeit"), 20);
    speedSlider->setMinimum(1);
    speedSlider->setPageStep(1);
    speedSlider->setValue(qRound(player->playbackRate() * 10));
    speedSlider->setFixedSize(160, Theme::metric("spaceLg"));
    speedLayout->addWidget(speedSlider);
    speedPopup->installEventFilter(this);
    connect(speed, &QToolButton::clicked, this, [this, speed, speedSlider] {
        speedPopup->adjustSize();
        speedPopup->move(speed->mapToGlobal(QPoint((speed->width() - speedPopup->width()) / 2,
                                                   -speedPopup->height())));
        speedPopup->setAttribute(Qt::WA_NoMouseReplay);
        speedPopup->show();
        speedSlider->setFocus(Qt::PopupFocusReason);
    });
    connect(speedSlider, &QSlider::valueChanged, this, [this](int value) {
        player->setPlaybackRate(value / 10.0);
    });
    connect(player, &QMediaPlayer::playbackRateChanged, this, [speed, speedSlider](qreal rate) {
        const QSignalBlocker blocked(speedSlider);
        speedSlider->setValue(qRound(rate * 10));
        speed->setText(QStringLiteral("%1×").arg(rate, 0, 'f', 1));
    });
    setButton(*volume, Icons::Volume, tr("Lautstärke"));
    volumePopup = attachVolumePopup(*volume, *audio);
    volumePopup->installEventFilter(this);
    expand->setIconSize(Theme::iconSize("iconStandard"));
    setButton(*expand, Icons::Expand, tr("Vollbild"));

    surface->setStyleSheet(Theme::style(R"(
        QWidget#videoControls { background: ${mediaScrim}; }
        QFrame#videoSpeedPopup {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderControl};
        }
        QLabel#videoHeading, QLabel#videoStatus, QToolButton#videoStart { background: ${mediaScrim}; }
        QLabel { color: ${textPrimary}; font-size: ${fontCaption}px; }
        QLabel#videoHeading { font-size: ${fontBody}px; font-weight: ${fontWeightEmphasis}; }
        QToolButton {
            color: ${textPrimary};
            background: transparent;
            border: ${borderWidth}px solid transparent;
        }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:pressed, QToolButton:checked { background: ${stateSelected}; }
        QToolButton:focus { border-color: ${borderFocus}; }
        QSlider::groove:horizontal { background: ${borderControl}; height: 4px; }
        QSlider::sub-page:horizontal { background: ${accent}; }
        QSlider::handle:horizontal {
            background: ${primaryAction};
            width: ${iconTiny}px;
            margin: -4px 0;
        }
        QSlider::handle:horizontal:disabled { background: ${borderControl}; }
    )"));

    auto *sink = new QVideoSink(this);
    player->setAudioOutput(audio);
    player->setVideoSink(sink);
    connect(player, &QMediaPlayer::metaDataChanged, this, [this] {
        const auto tracks = player->videoTracks();
        const auto metadata = tracks.value(player->activeVideoTrack(), player->metaData());
        QSize size = metadata.value(QMediaMetaData::Resolution).toSize();
        if (metadata.value(QMediaMetaData::Orientation).toInt() % 180 != 0) size.transpose();
        updateVideoSize(size);
    });
    connect(sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (!frame.isValid() || !started) return;
        surface->frame = frame;
        updateVideoSize(videoFrameSize(frame));
        surface->update();
    });
    connect(player, &QMediaPlayer::playingChanged, this, [this, sink](bool playing) {
        if (playing && !started) {
            started = true;
            surface->shadePoster = false;
            surface->frame = sink->videoFrame();
            if (surface->frame.isValid()) updateVideoSize(videoFrameSize(surface->frame));
            surface->update();
        }
        setButton(*play, playing ? Icons::Pause : Icons::Play, playing ? tr("Pause") : tr("Wiedergabe"));
        updateOverlays(surface->mouseOverVideo());
    });
    connect(player, &QMediaPlayer::durationChanged, this, &VideoPlayer::updateTime);
    connect(player, &QMediaPlayer::positionChanged, this, &VideoPlayer::updateTime);
    connect(player, &QMediaPlayer::seekableChanged, this, &VideoPlayer::updateTime);
    connect(player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &error) {
        speedPopup->hide();
        volumePopup->hide();
        status->setText(tr("Das Video konnte nicht wiedergegeben werden. %1").arg(error));
        updateOverlays(surface->mouseOverVideo());
    });
    connect(seek, &QSlider::valueChanged, this, [this](int value) {
        player->setPosition(player->duration() * value / timelineSteps);
    });
    connect(start, &QToolButton::clicked, this, &VideoPlayer::togglePlayback);
    connect(play, &QToolButton::clicked, this, &VideoPlayer::togglePlayback);
    connect(expand, &QToolButton::clicked, this, &VideoPlayer::toggleFullscreen);
    surface->installEventFilter(this);
    updateTime();
    updateOverlays(false);
}

void VideoPlayer::setSource(const QUrl &url, const QString &title, const QPixmap &thumbnail,
                            const QSize &videoSize) {
    speedPopup->hide();
    volumePopup->hide();
    if (fullscreen) fullscreen->reject();
    releaseThumbnailPlayer();
    delete std::exchange(thumbnailConversion, nullptr);
    started = false;
    clickedVideo = false;
    player->setSource({});
    player->videoSink()->setVideoFrame({});
    heading->setText(title);
    status->clear();
    surface->shadePoster = true;
    surface->frame = {};
    surface->poster = thumbnail.toImage();
    updateVideoSize(videoSize.isEmpty() ? defaultVideoSize : videoSize);
    if (!url.isEmpty()) {
        player->setSource(url);
        if (thumbnail.isNull()) extractThumbnail(url);
    }
    updateTime();
    updateOverlays(surface->mouseOverVideo());
    surface->update();
}

void VideoPlayer::extractThumbnail(const QUrl &url) {
    auto *reader = new QMediaPlayer(this);
    thumbnailPlayer = reader;
    auto *sink = new QVideoSink(reader);
    reader->setVideoSink(sink);
    connect(reader, &QMediaPlayer::mediaStatusChanged, reader, [this, reader, sink](QMediaPlayer::MediaStatus state) {
        if (thumbnailPlayer != reader) return;
        if (state == QMediaPlayer::LoadedMedia) {
            if (!reader->hasVideo() || !reader->isSeekable() || reader->duration() <= 0) {
                releaseThumbnailPlayer();
                return;
            }
            const qint64 midpoint = reader->duration() / 2;
            connect(sink, &QVideoSink::videoFrameChanged, reader, [this, reader, midpoint](const QVideoFrame &frame) {
                if (thumbnailPlayer != reader || !frame.isValid()) return;
                if (frame.endTime() < 0 || frame.endTime() >= midpoint * 1000) storeThumbnail(frame);
            }, Qt::QueuedConnection);
            reader->setPosition(midpoint);
            reader->play();
        } else if (state == QMediaPlayer::EndOfMedia || state == QMediaPlayer::InvalidMedia) {
            releaseThumbnailPlayer();
        }
    }, Qt::QueuedConnection);
    reader->setSource(url);
}

void VideoPlayer::storeThumbnail(const QVideoFrame &frame) {
    auto *conversion = new QFutureWatcher<QImage>(this);
    thumbnailConversion = conversion;
    connect(conversion, &QFutureWatcher<QImage>::finished, this, [this, conversion] {
        surface->poster = conversion->result();
        thumbnailConversion = nullptr;
        conversion->deleteLater();
        surface->update();
    });
    const QSize size = videoFrameSize(frame);
    if (!surface->frame.isValid()) updateVideoSize(size);
    conversion->setFuture(QtConcurrent::run([copy = QVideoFrame(frame), size]() mutable {
        const QSize target = size.scaled(size.boundedTo(thumbnailLimit), Qt::KeepAspectRatio)
            .expandedTo(QSize(1, 1));
        QImage image(target, QImage::Format_RGB32);
        image.fill(Qt::black);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        copy.paint(&painter, image.rect(), {.paintFlags = QVideoFrame::PaintOptions::DontDrawSubtitles});
        painter.end();
        return image;
    }));
    releaseThumbnailPlayer();
}

void VideoPlayer::releaseThumbnailPlayer() {
    if (auto *reader = std::exchange(thumbnailPlayer, nullptr)) {
        reader->stop();
        reader->deleteLater();
    }
}

QSize VideoPlayer::sizeHint() const {
    return {480, heightForWidth(480)};
}

int VideoPlayer::heightForWidth(int width) const {
    const auto size = surface->videoSize;
    return qCeil(width * double(size.height()) / size.width());
}

void VideoPlayer::updateVideoSize(const QSize &size) {
    if (size.isEmpty() || size == surface->videoSize) return;
    surface->videoSize = size;
    updateGeometry();
    updateOverlays(surface->mouseOverVideo());
    surface->update();
}

void VideoPlayer::togglePlayback() {
    if (player->source().isEmpty() || !status->text().isEmpty()) return;
    if (player->isPlaying()) player->pause();
    else player->play();
}

void VideoPlayer::updateTime() {
    const qint64 duration = player->duration();
    const qint64 position = player->position();
    const bool showHours = duration >= 3600000;
    time->setText(videoTime(position, showHours) + " / " + videoTime(duration, showHours));
    const QSignalBlocker blocked(seek);
    seek->setEnabled(player->isSeekable() && duration > 0);
    if (!seek->isSliderDown()) seek->setValue(duration > 0 ? position * timelineSteps / duration : 0);
}

void VideoPlayer::updateOverlays(bool hovered) {
    const QRect area = surface->videoRect();
    const bool failed = !status->text().isEmpty();
    const bool available = !player->source().isEmpty() && !failed;
    const bool showControls = available && started
        && (hovered || speedPopup->isVisible() || volumePopup->isVisible());
    const int inset = Theme::metric("spaceSm");
    const QRect overlay = area.adjusted(inset, inset, -inset, -inset);
    surface->setCursor(available && hovered ? Qt::PointingHandCursor : Qt::ArrowCursor);
    start->setGeometry(centeredRect(start->size(), area));
    start->setVisible(available && !started);
    heading->setGeometry(overlay.left(), overlay.top(), qMin(overlay.width(), heading->sizeHint().width()),
                         heading->sizeHint().height());
    heading->setVisible(showControls && !heading->text().isEmpty());
    const int controlHeight = controls->sizeHint().height();
    controls->setGeometry(area.left(), area.bottom() + 1 - controlHeight, area.width(), controlHeight);
    controls->setVisible(showControls);
    if (failed) {
        const int statusWidth = qMax(0, qMin(overlay.width(), 480));
        status->setGeometry(centeredRect(QSize(statusWidth, status->heightForWidth(statusWidth)), area));
    }
    status->setVisible(failed);
}

bool VideoPlayer::eventFilter(QObject *watched, QEvent *event) {
    if ((watched == speedPopup || watched == volumePopup) && event->type() == QEvent::Hide) {
        QTimer::singleShot(0, this, [this] { updateOverlays(surface->mouseOverVideo()); });
    }
    if (watched != surface) return QWidget::eventFilter(watched, event);
    switch (event->type()) {
        case QEvent::Enter:
        case QEvent::HoverMove:
        case QEvent::Resize:
            updateOverlays(surface->mouseOverVideo());
            break;
        case QEvent::Leave:
            updateOverlays(false);
            break;
        case QEvent::MouseButtonPress: {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            clickedVideo = mouse->button() == Qt::LeftButton && surface->videoRect().contains(mouse->position().toPoint());
            if (clickedVideo) return true;
            break;
        }
        case QEvent::MouseButtonRelease: {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && std::exchange(clickedVideo, false)) {
                if (surface->videoRect().contains(mouse->position().toPoint())) togglePlayback();
                return true;
            }
            break;
        }
        default:
            break;
    }
    return QWidget::eventFilter(watched, event);
}

void VideoPlayer::toggleFullscreen() {
    speedPopup->hide();
    volumePopup->hide();
    if (fullscreen) {
        fullscreen->reject();
        return;
    }
    fullscreen = new QDialog(this, Qt::FramelessWindowHint);
    useCustomDialogBackdrop(*fullscreen);
    fullscreen->setWindowModality(Qt::WindowModal);
    auto *fullLayout = new QVBoxLayout(fullscreen);
    fullLayout->setContentsMargins(0, 0, 0, 0);
    fullLayout->addWidget(surface);
    setButton(*expand, Icons::Close, tr("Vollbild verlassen"));
    connect(fullscreen, &QDialog::finished, this, [this] {
        auto *window = std::exchange(fullscreen, nullptr);
        speedPopup->hide();
        volumePopup->hide();
        surface->setParent(this);
        surface->setGeometry(rect());
        surface->show();
        setButton(*expand, Icons::Expand, tr("Vollbild"));
        window->deleteLater();
    });
    fullscreen->showFullScreen();
    surface->show();
}

void VideoPlayer::resizeEvent(QResizeEvent *event) {
    if (!fullscreen) surface->setGeometry(rect());
    QWidget::resizeEvent(event);
}

void VideoPlayer::hideEvent(QHideEvent *event) {
    speedPopup->hide();
    volumePopup->hide();
    if (fullscreen) fullscreen->reject();
    if (!player->source().isEmpty()) player->pause();
    updateOverlays(false);
    QWidget::hideEvent(event);
}

void VideoPlayer::closeEvent(QCloseEvent *event) {
    setSource({});
    QWidget::closeEvent(event);
}
