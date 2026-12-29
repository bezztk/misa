#pragma once

#include "Theme.h"

#include <QFontMetrics>
#include <QIcon>
#include <QList>
#include <QPainter>

namespace ChipStyle {

struct Chip {
    QString label;
    QColor foreground;
    QColor background;
    QIcon icon;
};

using Chips = QList<Chip>;

inline Chip tag(const QString &name) {
    auto background = Theme::color("accent");
    background.setAlpha(48);
    return {QStringLiteral("#") + name, Theme::color("textPrimary"), background, {}};
}

inline int horizontalInset() {
    return Theme::metric("spaceXs") + Theme::metric("spaceTight");
}

inline int preferredWidth(const Chips &chips, const QFontMetrics &metrics) {
    const int gap = Theme::metric("spaceXs");
    const int padding = 2 * horizontalInset();
    const int iconSpace = Theme::iconSize("iconSmall").width() + gap;
    int width = 0;
    for (const auto &chip : chips) {
        width += metrics.horizontalAdvance(chip.label) + padding + gap;
        if (!chip.icon.isNull()) {
            width += iconSpace;
        }
    }
    return chips.isEmpty() ? 0 : width - gap;
}

inline void paint(QPainter &painter, const Chips &chips, const QFontMetrics &metrics, const QRect &area) {
    if (chips.isEmpty() || area.isEmpty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const int gap = Theme::metric("spaceXs");
    const int inset = horizontalInset();
    const QSize iconSize = Theme::iconSize("iconSmall");
    const int radius = Theme::metric("radiusMd");
    int left = area.left();
    for (const auto &[label, foreground, background, icon] : chips) {
        const int iconSpace = icon.isNull() ? 0 : iconSize.width() + gap;
        const int labelSpace = area.right() + 1 - left - 2 * inset - iconSpace;
        if (labelSpace <= 0) {
            break;
        }
        const QString text = metrics.elidedText(label, Qt::ElideRight, labelSpace);
        if (text.isEmpty()) {
            break;
        }

        const int width = qMin(labelSpace, metrics.horizontalAdvance(text)) + 2 * inset + iconSpace;
        const QRect chip(left, area.top(), width, area.height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(background);
        painter.drawRoundedRect(chip, radius, radius);
        if (iconSpace > 0) {
            icon.paint(&painter, QRect(chip.left() + inset, chip.top() + (chip.height() - iconSize.height()) / 2,
                                       iconSize.width(), iconSize.height()));
        }
        painter.setPen(foreground);
        painter.drawText(chip.adjusted(inset + iconSpace, 0, -inset, 0), Qt::AlignVCenter | Qt::TextSingleLine, text);
        left += width + gap;
    }
    painter.restore();
}

} // namespace ChipStyle
