#include "ScrollViewer.h"

#include <QApplication>
#include <QKeyEvent>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <QVariant>
#include <QWheelEvent>
#include <cmath>

namespace {

constexpr auto scrollIntensityProperty = "scrollIntensity";

class ScrollControls final : public QObject {
    Q_OBJECT

public:
    explicit ScrollControls(QAbstractScrollArea &area) : QObject(&area), area(area) {
        area.horizontalScrollBar()->installEventFilter(this);
        area.verticalScrollBar()->installEventFilter(this);
        if (qobject_cast<QScrollArea *>(&area)) {
            area.installEventFilter(this);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == &area && event->type() == QEvent::KeyPress) {
            return handleJumpKey(*static_cast<QKeyEvent *>(event));
        }
        if (watched != &area && event->type() == QEvent::Wheel && !scalingWheel) {
            return scaleWheel(*watched, *static_cast<QWheelEvent *>(event));
        }
        return false;
    }

private:
    bool handleJumpKey(QKeyEvent &key) const {
        if ((key.modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier
            || (key.key() != Qt::Key_Home && key.key() != Qt::Key_End)) {
            return false;
        }
        auto *bar = area.verticalScrollBar();
        if (bar->minimum() == bar->maximum()) {
            return false;
        }
        bar->triggerAction(key.key() == Qt::Key_Home ? QScrollBar::SliderToMinimum : QScrollBar::SliderToMaximum);
        key.accept();
        return true;
    }

    bool scaleWheel(QObject &bar, QWheelEvent &wheel) {
        const double intensity = area.property(scrollIntensityProperty).toDouble();
        if (!std::isfinite(intensity) || intensity <= 0.0 || intensity == 1.0
            || wheel.modifiers().testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier)) {
            return false;
        }

        // Qt has already chosen the scrollbar and still handles the scaled input itself.
        QWheelEvent scaled(wheel.position(), wheel.globalPosition(), wheel.pixelDelta() * intensity,
                           wheel.angleDelta() * intensity, wheel.buttons(), wheel.modifiers(), wheel.phase(),
                           wheel.inverted(), wheel.source(), wheel.pointingDevice());
        scaled.setTimestamp(wheel.timestamp());
        scaled.setAccepted(wheel.isAccepted());
        const QScopedValueRollback guard(scalingWheel, true);
        QCoreApplication::sendEvent(&bar, &scaled);
        wheel.setAccepted(scaled.isAccepted());
        return true;
    }

    QAbstractScrollArea &area;
    bool scalingWheel = false;
};

class ScrollViewerInstaller final : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Show) {
            auto *area = qobject_cast<QAbstractScrollArea *>(watched);
            if (area && !area->findChild<ScrollControls *>(Qt::FindDirectChildrenOnly)) {
                new ScrollControls(*area);
            }
        }
        return false;
    }
};

}

void ScrollViewer::install(QApplication &app) {
    app.installEventFilter(new ScrollViewerInstaller(&app));
}

void ScrollViewer::setScrollIntensity(QAbstractScrollArea &area, const double scrollIntensity) {
    area.setProperty(scrollIntensityProperty, scrollIntensity);
}

#include "ScrollViewer.moc"
