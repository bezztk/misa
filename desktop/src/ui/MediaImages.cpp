#include "MediaImages.h"
#include "ImageLightbox.h"
#include "Theme.h"

#include "../api/ApiClient.h"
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
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPointer>
#include <QScreen>
#include <QStandardPaths>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QtConcurrentRun>

#include <memory>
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
    std::function<void(const QPixmap &)> ready, const bool orient
) {
    if (file.isEmpty()) {
        ready({});
        return;
    }
    const QString cacheKey = QString("media|%1|%2|%3x%4|%5")
        .arg(file).arg(QFileInfo(file).lastModified().toMSecsSinceEpoch())
        .arg(maximumSize.width()).arg(maximumSize.height()).arg(orient);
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
    watcher->setFuture(QtConcurrent::run([file, maximumSize, orient] {
        QImageReader reader(file);
        reader.setAutoTransform(orient);
        const QSize size = reader.size();
        if (size.width() > maximumSize.width() || size.height() > maximumSize.height()) {
            reader.setScaledSize(size.scaled(maximumSize, Qt::KeepAspectRatio));
        }
        return reader.read();
    }));
}

QRect mediaImageCrop(const QPixmap &image, const QSize &target) {
    QRect source(QPoint(), target.scaled(image.size(), Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    source.moveCenter(image.rect().center());
    return source;
}

ImageExpandHover::ImageExpandHover(QObject &owner, std::function<void()> changed) {
    animation.setDuration(150);
    animation.setStartValue(0.0);
    animation.setEndValue(1.0);
    animation.setEasingCurve(QEasingCurve::InOutQuad);
    QObject::connect(&animation, &QVariantAnimation::valueChanged, &owner, std::move(changed));
}

void ImageExpandHover::animate(const bool active) {
    animation.setDirection(active ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
    animation.start();
}

void ImageExpandHover::reset() {
    animation.stop();
    animation.setCurrentTime(0);
    clearPreview();
}

void ImageExpandHover::clearPreview() {
    blurredImage = {};
}

MediaImage::MediaImage(QWidget *parent, const Qt::AspectRatioMode mode)
    : QAbstractButton(parent), mode(mode), hover(*this, [this] { update(); }) {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void MediaImage::setFile(const QString &file, const QSize &maximumSize) {
    setPixmap({});
    const int currentRequest = requestId;
    loadMediaPixmap(*this, file, maximumSize, [this, currentRequest](const QPixmap &pixmap) {
        if (currentRequest == requestId) {
            setPixmap(pixmap);
        }
    });
}

void MediaImage::setPixmap(const QPixmap &pixmap) {
    ++requestId;
    image = pixmap;
    hover.clearPreview();
    update();
}

void MediaImage::enableExpandHover() {
    expandHover = true;
    setCursor(Qt::PointingHandCursor);
}

void MediaImage::setTransparentBackground() {
    transparentBackground = true;
    update();
}

bool MediaImage::event(QEvent *event) {
    if (expandHover && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
        hover.animate(event->type() == QEvent::Enter);
    }
    return QAbstractButton::event(event);
}

void MediaImage::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!transparentBackground) {
        QPainterPath outline;
        outline.addRoundedRect(rect(), 4, 4);
        painter.setClipPath(outline);
        painter.fillRect(rect(), Theme::color("surfaceRaised"));
    }
    if (image.isNull()) {
        const QRect icon(rect().center() - QPoint(14, 14), QSize(28, 28));
        if (transparentBackground) {
            Icons::get(Icons::Images, Theme::color("textDisabled")).paint(&painter, icon);
        } else {
            style()->standardIcon(QStyle::SP_MediaPlay).paint(&painter, icon, Qt::AlignCenter, QIcon::Disabled);
        }
        return;
    }

    QRect source = image.rect();
    QRect target = rect();
    if (mode == Qt::KeepAspectRatioByExpanding) {
        source = mediaImageCrop(image, size());
    } else {
        target.setSize(image.size().scaled(size(), Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
    }
    painter.drawPixmap(target, image, source);
    hover.paint(painter, image, source, target, rect(), devicePixelRatioF(), QStringLiteral("Vergrößern"));
}

void ImageExpandHover::paint(QPainter &painter, const QPixmap &image, const QRect &source,
    const QRect &target, const QRect &bounds, const qreal scale, const QString &label) {
    const qreal progress = animation.currentValue().toReal();
    if (progress <= 0.0 || target.isEmpty()) {
        return;
    }

    if (blurredImage.size() != target.size() * scale || blurredImage.devicePixelRatio() != scale) {
        blurredImage = blurredPreview(image, source, target.size(), scale);
    }
    painter.save();
    painter.setOpacity(progress);
    painter.drawPixmap(target, blurredImage);
    painter.fillRect(target, Theme::color("mediaScrim"));

    const QColor textColor = Theme::color("textPrimary");
    QFont labelFont = painter.font();
    labelFont.setPixelSize(Theme::metric("fontCaption"));
    labelFont.setWeight(QFont::DemiBold);
    painter.setFont(labelFont);
    painter.setPen(textColor);
    painter.drawText(bounds, Qt::AlignCenter, label);

    constexpr int iconSize = 14;
    const int iconTop = bounds.y() + (bounds.height() - painter.fontMetrics().height()) / 2
        - Theme::metric("spaceTight") - iconSize;
    static const QIcon expandIcon = Icons::get(Icons::Expand, textColor);
    expandIcon.paint(&painter, QRect(bounds.x() + (bounds.width() - iconSize) / 2, iconTop, iconSize, iconSize));
    painter.restore();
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

namespace {
void showDownloadedImage(
    QWidget *parent, const std::function<void(const QString &, ApiClient::LoadFinished)> &downloadImage
) {
    const auto download = std::make_shared<QTemporaryDir>();
    if (!download->isValid()) {
        QMessageBox::warning(parent, "Bild öffnen", download->errorString());
        return;
    }
    const QString path = download->filePath(QStringLiteral("preview"));
    ImageLightbox lightbox(*parent);
    const QScreen *screen = parent->screen();
    const QSize maximum = screen->size() * screen->devicePixelRatio();
    const QPointer<ImageLightbox> dialog(&lightbox);
    downloadImage(path, [dialog, path, download, maximum](const bool success) {
        if (!dialog) return;
        if (!success) {
            QTimer::singleShot(0, dialog, &QDialog::reject);
            return;
        }
        loadMediaPixmap(*dialog, path, maximum, [dialog, download](const QPixmap &pixmap) {
            if (!dialog) return;
            if (pixmap.isNull()) {
                dialog->reject();
                QMessageBox::warning(dialog->parentWidget(), "Bild öffnen", "Das Bild konnte nicht angezeigt werden.");
            } else {
                dialog->setPixmap(pixmap);
            }
        }, true);
    });
    lightbox.exec();
}
}

void showMediaAssetImage(QWidget *parent, ApiClient &apiClient, const int id) {
    showDownloadedImage(parent, [&apiClient, id](const QString &path, ApiClient::LoadFinished finished) {
        apiClient.downloadMediaImage(id, path, std::move(finished));
    });
}

void showProductImage(QWidget *parent, ApiClient &apiClient, const int id) {
    showDownloadedImage(parent, [&apiClient, id](const QString &path, ApiClient::LoadFinished finished) {
        apiClient.downloadProductImage(id, path, std::move(finished));
    });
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
