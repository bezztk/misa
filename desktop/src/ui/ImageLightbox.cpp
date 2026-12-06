#include "ImageLightbox.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QEvent>
#include <QPainter>

ImageLightbox::ImageLightbox(QWidget &parent)
    : QDialog(parent.window(), Qt::FramelessWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAccessibleName(tr("Bildansicht"));
    parentWidget()->installEventFilter(this);
}

void ImageLightbox::setPixmap(const QPixmap &pixmap) {
    image = pixmap;
    fitToParent();
    update();
}

int ImageLightbox::exec() {
    fitToParent();
    return execDialog(*this, false, DialogBackdropStyle::Dark);
}

bool ImageLightbox::eventFilter(QObject *watched, QEvent *event) {
    if (watched == parentWidget() && (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
        fitToParent();
    }
    return QDialog::eventFilter(watched, event);
}

void ImageLightbox::paintEvent(QPaintEvent *) {
    if (!image.isNull()) {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(rect(), image);
    }
}

void ImageLightbox::fitToParent() {
    const QWidget *window = parentWidget();
    const QRect bounds(window->mapToGlobal(QPoint()), window->size());
    const int margin = Theme::metric("spaceLg");
    const int sideMargin = qMax(margin, bounds.width() * 5 / 100);
    const QSize minimumSize(1, 1);
    const QSize available = (bounds.size() - QSize(2 * sideMargin, 2 * margin)).expandedTo(minimumSize);
    const QSize imageSize = image.isNull() ? minimumSize : image.size().scaled(available, Qt::KeepAspectRatio);
    QRect target(QPoint(), imageSize.expandedTo(minimumSize));
    target.moveCenter(bounds.center());
    setGeometry(target);
}
