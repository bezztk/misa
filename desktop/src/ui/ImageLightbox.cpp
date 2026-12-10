#include "ImageLightbox.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QEvent>
#include <QMouseEvent>
#include <QMovie>
#include <QPainter>

ImageLightbox::ImageLightbox(QWidget &parent, const QString &caption)
    : QDialog(parent.window(), Qt::FramelessWindowHint), caption(caption) {
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowModality(Qt::WindowModal);
    setAccessibleName(tr("Bildansicht"));
    useCustomDialogBackdrop(*this);
    parentWidget()->installEventFilter(this);
}

void ImageLightbox::setPixmap(const QPixmap &pixmap) {
    image = pixmap;
    update();
}

bool ImageLightbox::playGif(const QString &file) {
    auto *movie = new QMovie(file, "gif", this);
    if (!movie->isValid()) {
        delete movie;
        return false;
    }
    connect(movie, &QMovie::frameChanged, this, [this, movie] {
        setPixmap(movie->currentPixmap());
    });
    movie->start();
    return true;
}

int ImageLightbox::exec() {
    fitToParent();
    return QDialog::exec();
}

bool ImageLightbox::eventFilter(QObject *watched, QEvent *event) {
    if (watched == parentWidget() && (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
        fitToParent();
    }
    return QDialog::eventFilter(watched, event);
}

void ImageLightbox::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        pressedOutside = !imageFrame().contains(event->position().toPoint());
    }
    event->accept();
}

void ImageLightbox::mouseReleaseEvent(QMouseEvent *event) {
    event->accept();
    if (event->button() == Qt::LeftButton) {
        const bool close = pressedOutside && !imageFrame().contains(event->position().toPoint());
        pressedOutside = false;
        if (close) reject();
    }
}

void ImageLightbox::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.fillRect(rect(), Theme::color("dialogBackdropDark"));
    if (image.isNull()) return;

    const QRect frame = imageFrame();
    const int border = Theme::metric("borderWidth");
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(frame.adjusted(border, border, -border, -border), image);
    painter.setPen(QPen(Theme::color("borderControl"), border));
    const qreal inset = border / 2.0;
    painter.drawRect(QRectF(frame).adjusted(inset, inset, -inset, -inset));
    if (!caption.isEmpty()) {
        const int margin = Theme::metric("spaceLg");
        const int gap = Theme::metric("spaceSm");
        const QRect captionRect(margin, frame.bottom() + 1 + gap, width() - 2 * margin, fontMetrics().height());
        painter.setPen(Qt::white);
        painter.drawText(captionRect, Qt::AlignHCenter | Qt::AlignVCenter,
                         fontMetrics().elidedText(caption, Qt::ElideLeft, captionRect.width()));
    }
}

void ImageLightbox::fitToParent() {
    const QWidget *window = parentWidget();
    setGeometry(QRect(window->mapToGlobal(QPoint()), window->size()));
}

QRect ImageLightbox::imageFrame() const {
    if (image.isNull()) return {};

    const int border = Theme::metric("borderWidth");
    const int margin = Theme::metric("spaceLg");
    const int sideMargin = qMax(margin, width() / 10);
    const int captionHeight = caption.isEmpty() ? 0 : fontMetrics().height() + Theme::metric("spaceSm");
    const int verticalMargin = qMax(qMax(margin, height() * 8 / 100), captionHeight);
    const QSize minimumSize(1, 1);
    const QSize framePadding(2 * border, 2 * border);
    const QSize available = (size() - QSize(2 * sideMargin, 2 * verticalMargin) - framePadding)
        .expandedTo(minimumSize);
    const QSize imageSize = image.size().scaled(available, Qt::KeepAspectRatio).expandedTo(minimumSize);
    QRect frame(QPoint(), imageSize + framePadding);
    frame.moveCenter(rect().center());
    return frame;
}
