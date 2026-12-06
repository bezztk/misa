#include "MediaImages.h"
#include "ImageLightbox.h"
#include "Theme.h"

#include "../models/Media.h"
#include "resources/Icons.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGridLayout>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QScreen>
#include <QStandardPaths>
#include <QStyle>
#include <QtConcurrentRun>

#include <utility>

namespace {
QPixmap blurredPreview(const QPixmap &image, const QRect &source, const QSize &size, const qreal scale) {
    QPixmap preview(size * scale);
    preview.setDevicePixelRatio(scale);
    preview.fill(Qt::transparent);

    QGraphicsScene scene;
    auto *item = scene.addPixmap(image);
    item->setTransformationMode(Qt::SmoothTransformation);
    auto *blur = new QGraphicsBlurEffect;
    blur->setBlurRadius(5 * scale);
    item->setGraphicsEffect(blur);

    QPainter painter(&preview);
    scene.render(&painter, QRectF(QPointF(), size), source, Qt::IgnoreAspectRatio);
    return preview;
}
}

QString mediaImagePath(const Media &media, const QString &name, const QString &tmdbPath) {
    const QString extension = QFileInfo(tmdbPath).suffix();
    if (extension.isEmpty() || (media.mediaType != "movie" && media.mediaType != "tv")) {
        return {};
    }
    return QString("%1/%2/%3.%4").arg(media.mediaType, QString::number(media.tmdbId), name, extension);
}

QString mediaImageFile(const QString &relativePath) {
    if (relativePath.isEmpty()) {
        return {};
    }
    const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    return appData.filePath("media/" + relativePath);
}

void loadMediaPixmap(
    QObject &owner, const QString &file, const QSize &maximumSize,
    std::function<void(const QPixmap &)> ready
) {
    if (file.isEmpty()) {
        ready({});
        return;
    }
    const QString cacheKey = QString("media|%1|%2|%3x%4")
        .arg(file).arg(QFileInfo(file).lastModified().toMSecsSinceEpoch())
        .arg(maximumSize.width()).arg(maximumSize.height());
    QPixmap cached;
    if (QPixmapCache::find(cacheKey, &cached)) {
        ready(cached);
        return;
    }

    auto *watcher = new QFutureWatcher<QImage>(&owner);
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, &owner,
        [watcher, cacheKey, ready = std::move(ready)] {
            const QPixmap pixmap = QPixmap::fromImage(watcher->result());
            watcher->deleteLater();
            if (!pixmap.isNull()) {
                QPixmapCache::insert(cacheKey, pixmap);
            }
            ready(pixmap);
        });
    watcher->setFuture(QtConcurrent::run([file, maximumSize] {
        QImageReader reader(file);
        const QSize size = reader.size();
        if (size.width() > maximumSize.width() || size.height() > maximumSize.height()) {
            reader.setScaledSize(size.scaled(maximumSize, Qt::KeepAspectRatio));
        }
        return reader.read();
    }));
}

MediaImage::MediaImage(QWidget *parent, const Qt::AspectRatioMode mode)
    : QAbstractButton(parent), mode(mode) {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    hoverAnimation.setDuration(150);
    hoverAnimation.setStartValue(0.0);
    hoverAnimation.setEndValue(1.0);
    hoverAnimation.setEasingCurve(QEasingCurve::InOutQuad);
    connect(&hoverAnimation, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void MediaImage::setFile(const QString &file, const QSize &maximumSize) {
    const int currentRequest = ++requestId;
    image = {};
    blurredImage = {};
    update();
    loadMediaPixmap(*this, file, maximumSize, [this, currentRequest](const QPixmap &pixmap) {
        if (currentRequest == requestId) {
            image = pixmap;
            update();
        }
    });
}

void MediaImage::enableExpandHover() {
    expandHover = true;
    setCursor(Qt::PointingHandCursor);
}

bool MediaImage::event(QEvent *event) {
    if (expandHover && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
        hoverAnimation.setDirection(event->type() == QEvent::Enter
            ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        hoverAnimation.start();
    }
    return QAbstractButton::event(event);
}

void MediaImage::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath outline;
    outline.addRoundedRect(rect(), 4, 4);
    painter.setClipPath(outline);
    painter.fillRect(rect(), Theme::color("surfaceRaised"));
    if (image.isNull()) {
        const QRect icon(rect().center() - QPoint(14, 14), QSize(28, 28));
        style()->standardIcon(QStyle::SP_MediaPlay).paint(&painter, icon, Qt::AlignCenter, QIcon::Disabled);
        return;
    }

    QRect source = image.rect();
    QRect target = rect();
    if (mode == Qt::KeepAspectRatioByExpanding) {
        source.setSize(size().scaled(image.size(), Qt::KeepAspectRatio));
        source.moveCenter(image.rect().center());
    } else {
        target.setSize(image.size().scaled(size(), Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
    }
    painter.drawPixmap(target, image, source);

    const qreal progress = hoverAnimation.currentValue().toReal();
    if (progress <= 0.0 || target.isEmpty()) {
        return;
    }

    const qreal scale = devicePixelRatioF();
    if (blurredImage.size() != target.size() * scale || blurredImage.devicePixelRatio() != scale) {
        blurredImage = blurredPreview(image, source, target.size(), scale);
    }
    painter.setOpacity(progress);
    painter.drawPixmap(target, blurredImage);
    painter.fillRect(target, Theme::color("mediaScrim"));

    const QColor textColor = Theme::color("textPrimary");
    QFont labelFont = font();
    labelFont.setPixelSize(Theme::metric("fontCaption"));
    labelFont.setWeight(QFont::DemiBold);
    painter.setFont(labelFont);
    painter.setPen(textColor);
    painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("Vergrößern"));

    constexpr int iconSize = 14;
    const int iconTop = (height() - painter.fontMetrics().height()) / 2 - Theme::metric("spaceTight") - iconSize;
    static const QIcon expandIcon = Icons::get(Icons::Expand, textColor);
    expandIcon.paint(&painter, QRect((width() - iconSize) / 2, iconTop, iconSize, iconSize));
}

void showMediaImage(QWidget *parent, const QString &file) {
    if (file.isEmpty()) {
        return;
    }

    ImageLightbox lightbox(*parent);
    const QScreen *screen = parent->screen();
    const QSize maximumSize = screen->size() * screen->devicePixelRatio();
    loadMediaPixmap(lightbox, file, maximumSize, [&lightbox](const QPixmap &pixmap) {
        if (pixmap.isNull()) {
            lightbox.reject();
        } else {
            lightbox.setPixmap(pixmap);
        }
    });
    lightbox.exec();
}

MediaGallery::MediaGallery(QWidget *parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->setAlignment(Qt::AlignLeft | Qt::AlignTop);
}

void MediaGallery::setFiles(const QStringList &newFiles) {
    for (MediaImage *image : images) {
        delete image;
    }
    images.clear();
    files = newFiles;
    columns = 0;
    for (int index = 0; index < files.size(); ++index) {
        auto *image = new MediaImage(this, Qt::KeepAspectRatio);
        image->setAccessibleName(QString("Galeriebild %1 öffnen").arg(index + 1));
        image->enableExpandHover();
        image->setFile(files[index], QSize(1100, 720));
        connect(image, &MediaImage::clicked, this, [this, index] {
            showMediaImage(this, files[index]);
        });
        images.push_back(image);
    }
    arrangeImages();
}

void MediaGallery::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    arrangeImages();
}

void MediaGallery::arrangeImages() {
    if (images.empty()) {
        return;
    }
    const int spacing = layout->spacing();
    const int newColumns = width() >= 520 && images.size() > 1 ? 2 : 1;
    const int imageWidth = qMax(1, (width() - spacing * (newColumns - 1)) / newColumns);
    if (columns != newColumns) {
        columns = newColumns;
        for (int index = 0; index < static_cast<int>(images.size()); ++index) {
            layout->removeWidget(images[index]);
            layout->addWidget(images[index], index / columns, index % columns);
        }
    }
    for (MediaImage *image : images) {
        image->setFixedSize(imageWidth, qMax(1, imageWidth * 9 / 16));
    }
}
