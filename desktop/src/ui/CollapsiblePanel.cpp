#include "CollapsiblePanel.h"

#include "Theme.h"
#include "resources/Icons.h"

#include <QShowEvent>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>

#include <utility>

CollapsiblePanel::CollapsiblePanel(QWidget &content, QToolButton &toggle, Options options, QWidget *parent)
    : QFrame(parent), content(content), toggle(toggle), options(std::move(options)),
      minimumOpenWidth(qBound(1, content.minimumWidth() > 0 ? content.minimumWidth() : content.minimumSizeHint().width(),
                              qMax(1, content.maximumWidth()))),
      maximumOpenWidth(qMax(1, content.maximumWidth())),
      rememberedWidth(this->options.initialWidthPercent > 0 ? 0 : this->options.expandedWidth) {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    content.setParent(this);
    content.show();

    animation.setDuration(200);
    animation.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &width) {
        if (animation.state() == QAbstractAnimation::Running) applyWidth(width.toInt());
    });
    connect(&animation, &QVariantAnimation::finished, this, &CollapsiblePanel::settle);

    toggle.setCheckable(true);
    toggle.setChecked(false);
    updateToggle();
    settle();
    connect(&toggle, &QToolButton::toggled, this, [this](const bool expanded) {
        updateToggle();
        transition();
        emit expandedChanged(expanded);
    });
}

void CollapsiblePanel::attachToSplitter(QSplitter &splitter, QWidget &adjacentContent) {
    this->splitter = &splitter;
    this->adjacentContent = &adjacentContent;
    settle();
    connect(&splitter, &QSplitter::splitterMoved, this, [this] {
        if (!isVisible() || !toggle.isChecked() || transitionWidth > 0) return;
        rememberedWidth = width();
        emit splitterWidthChanged(rememberedWidth);
    });
}

void CollapsiblePanel::setAvailable(const bool available) {
    if (this->available == available) return;
    if (!available && splitter && isVisible() && toggle.isChecked() && transitionWidth == 0) {
        rememberedWidth = width();
    }
    this->available = available;
    toggle.setVisible(available);
    animation.stop();
    settle();
}

void CollapsiblePanel::updateToggle() {
    const bool expanded = toggle.isChecked();
    const auto &defaultIcon = options.side == Side::Left
        ? (expanded ? Icons::PanelLeftClose : Icons::PanelLeftOpen)
        : (expanded ? Icons::PanelRightClose : Icons::PanelRightOpen);
    const auto *customIcon = expanded ? options.closeIcon : options.openIcon;
    toggle.setIcon(Icons::get(customIcon ? *customIcon : defaultIcon, Theme::color("textSecondary")));
    const QString &label = expanded ? options.closeLabel : options.openLabel;
    toggle.setToolTip(label);
    toggle.setAccessibleName(label);
}

void CollapsiblePanel::transition() {
    if (!available || !parentWidget()->isVisible()) {
        animation.stop();
        settle();
        return;
    }

    const bool expanded = toggle.isChecked();
    const auto direction = expanded ? QAbstractAnimation::Forward : QAbstractAnimation::Backward;
    if (animation.state() == QAbstractAnimation::Running) {
        animation.setDirection(direction);
        return;
    }
    if (!expanded && splitter && isVisible()) rememberedWidth = width();

    const int openWidth = expanded ? expandedWidth() : width();
    if (openWidth <= options.collapsedWidth) {
        settle();
        return;
    }

    transitionWidth = openWidth;
    setCompact(false);
    applyWidth(expanded ? options.collapsedWidth : openWidth);
    show();
    animation.setStartValue(options.collapsedWidth);
    animation.setEndValue(openWidth);
    animation.setDirection(direction);
    animation.start();
}

void CollapsiblePanel::settle() {
    const bool expanded = toggle.isChecked();
    int width = options.collapsedWidth;
    if (expanded) width = transitionWidth > 0 ? transitionWidth : expandedWidth();
    transitionWidth = 0;
    setCompact(!expanded && options.collapsedWidth > 0);
    if (!available || width == 0) {
        hide();
        setFixedWidth(0);
        return;
    }

    if (isHidden()) {
        setFixedWidth(width);
        show();
    }
    applyWidth(width);
    if (expanded && splitter) {
        setMinimumWidth(qMin(minimumOpenWidth, width));
        setMaximumWidth(maximumOpenWidth);
    }
    positionContent();
}

void CollapsiblePanel::setCompact(const bool compact) {
    if (this->compact == compact) return;
    this->compact = compact;
    emit compactChanged(compact);
}

QSize CollapsiblePanel::sizeHint() const {
    const QSize preferred = content.sizeHint();
    const int initialWidth = options.expandedWidth > 0 ? options.expandedWidth : preferred.width();
    return {rememberedWidth > 0 ? rememberedWidth : initialWidth, preferred.height()};
}

void CollapsiblePanel::resizeEvent(QResizeEvent *event) {
    QFrame::resizeEvent(event);
    positionContent();
}

void CollapsiblePanel::showEvent(QShowEvent *event) {
    QFrame::showEvent(event);
    if (splitter && options.initialWidthPercent > 0 && rememberedWidth == 0 && toggle.isChecked()) {
        QTimer::singleShot(0, this, [this] {
            if (isVisible() && rememberedWidth == 0 && toggle.isChecked() && transitionWidth == 0) settle();
        });
    }
}

void CollapsiblePanel::positionContent() {
    // Keep the content laid out at its open width while the frame clips it.
    const int contentWidth = transitionWidth > 0 ? transitionWidth : width();
    const int left = options.side == Side::Right ? width() - contentWidth : 0;
    content.setGeometry(left, 0, contentWidth, height());
}

void CollapsiblePanel::applyWidth(const int width) {
    auto sizes = splitter ? splitter->sizes() : QList<int>{};
    setFixedWidth(width);
    if (splitter && !isHidden()) {
        const int panelIndex = splitter->indexOf(this);
        const int contentIndex = splitter->indexOf(adjacentContent);
        const int combined = sizes[panelIndex] + sizes[contentIndex];
        if (combined > 0) {
            sizes[panelIndex] = width;
            sizes[contentIndex] = qMax(0, combined - width);
            splitter->setSizes(sizes);
        }
    }
    positionContent();
}

int CollapsiblePanel::adjacentWidth() {
    if (!splitter || !splitter->isVisible()) return 0;
    const auto sizes = splitter->sizes();
    return sizes[splitter->indexOf(this)] + sizes[splitter->indexOf(adjacentContent)];
}

int CollapsiblePanel::expandedWidth() {
    const int combined = adjacentWidth();
    if (rememberedWidth == 0 && options.initialWidthPercent > 0 && combined > 0) {
        rememberedWidth = combined * options.initialWidthPercent / 100;
        if (options.expandedWidth > 0) rememberedWidth = qMin(rememberedWidth, options.expandedWidth);
    }
    int maximum = maximumOpenWidth;
    if (combined > 0) {
        const int contentMinimum = qMax(adjacentContent->minimumWidth(), adjacentContent->minimumSizeHint().width());
        maximum = qMin(maximum, qMax(minimumOpenWidth, combined - contentMinimum));
    }
    return qBound(minimumOpenWidth, sizeHint().width(), maximum);
}
