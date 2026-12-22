#include "SmoothScrolling.h"

#include <QApplication>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <algorithm>

namespace {

constexpr int animationDuration = 120;
constexpr double wheelNotch = 120.0;

class ScrollAnimation final : public QVariantAnimation {
    Q_OBJECT

public:
    explicit ScrollAnimation(QScrollBar &bar)
        : QVariantAnimation(&bar), bar(bar), target(bar.value()) {
        setDuration(animationDuration);
        setEasingCurve(QEasingCurve::OutCubic);
        connect(this, &QVariantAnimation::valueChanged, this, [this](const QVariant &position) {
            if (state() == Running) {
                const QScopedValueRollback guard(applyingScroll, true);
                this->bar.setValue(qRound(position.toDouble()));
            }
        });
        connect(&bar, &QScrollBar::valueChanged, this, [this] {
            if (!applyingScroll) {
                reset();
            }
        });
        connect(&bar, &QScrollBar::rangeChanged, this, &ScrollAnimation::reset);
        connect(&bar, &QScrollBar::sliderPressed, this, &ScrollAnimation::reset);
    }

    bool scrollBy(const double distance) {
        const int position = bar.value();
        const bool forward = distance > 0;
        if (forward != scrollingForward) {
            reset();
            scrollingForward = forward;
        }
        if (position == (forward ? bar.maximum() : bar.minimum())) {
            return false;
        }

        const double nextTarget = std::clamp(target + distance, double(bar.minimum()), double(bar.maximum()));
        if (nextTarget != target) {
            target = nextTarget;
            stop();
            if (qRound(target) != position) {
                setStartValue(double(position));
                setEndValue(target);
                start();
            }
        }
        return true;
    }

private:
    void reset() {
        stop();
        target = bar.value();
    }

    QScrollBar &bar;
    double target;
    bool scrollingForward = false;
    bool applyingScroll = false;
};

class SmoothScrollingFilter final : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() != QEvent::Wheel) {
            return false;
        }
        // Qt forwards viewport wheel events to the scrollbar that should move.
        auto *bar = qobject_cast<QScrollBar *>(watched);
        if (!bar || bar->property("nativeScrolling").toBool() || !bar->isEnabled()
            || bar->isSliderDown() || bar->minimum() == bar->maximum()) {
            return false;
        }

        auto *wheel = static_cast<QWheelEvent *>(event);
        if (!wheel->pixelDelta().isNull() || wheel->phase() != Qt::NoScrollPhase
            || wheel->modifiers() != Qt::NoModifier) {
            return false;
        }
        const QPoint angle = wheel->angleDelta();
        const bool horizontal = qAbs(angle.x()) > qAbs(angle.y());
        if (!horizontal && angle.x() != 0 && bar->orientation() == Qt::Horizontal) {
            return false;
        }

        const double steps = (horizontal ? angle.x() : angle.y()) / wheelNotch;
        const double page = bar->pageStep();
        const int scrollLines = QApplication::wheelScrollLines() == 0 ? 0 : 1;
        double distance = std::clamp(steps * scrollLines * bar->singleStep(), -page, page);
        if (bar->invertedControls()) {
            distance = -distance;
        }
        if (distance == 0.0) {
            return false;
        }

        auto *animation = bar->findChild<ScrollAnimation *>(Qt::FindDirectChildrenOnly);
        if (!animation) {
            animation = new ScrollAnimation(*bar);
        }
        if (!animation->scrollBy(distance)) {
            return false;
        }
        wheel->accept();
        return true;
    }
};

}

void installSmoothScrolling(QApplication &app) {
    app.installEventFilter(new SmoothScrollingFilter(&app));
}

#include "SmoothScrolling.moc"
