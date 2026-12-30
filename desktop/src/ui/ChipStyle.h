#pragma once

#include "../models/Tag.h"
#include "Theme.h"
#include "resources/Icons.h"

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
    QColor border = {};
};

using Chips = QList<Chip>;

inline QColor tagBackground() {
    auto background = Theme::color("accent");
    background.setAlpha(48);
    return background;
}

inline Chip tag(const AssignedTag &tag) {
    static const QIcon icon = Icons::get(Icons::Hashtag);
    return {tag.name, Theme::color("textPrimary"), tagBackground(), icon,
            tag.isGlobal ? Theme::color("accent") : QColor{}};
}

inline Chip phase(const QString &name) {
    return {QStringLiteral("#") + name, Theme::color("textPrimary"), tagBackground(), {}};
}

inline constexpr auto tagDisplayOrder = [](const auto &left, const auto &right) {
    if (left.isGlobal != right.isGlobal) {
        return left.isGlobal;
    }
    return QString::localeAwareCompare(left.name.toCaseFolded(), right.name.toCaseFolded()) < 0;
};

inline const QString &tagButtonStyle() {
    static const QColor background = tagBackground();
    static const QString style = Theme::style(R"(
        QPushButton[tagChip="true"], QToolButton[tagChip="true"] {
            background: rgba(%1, %2, %3, %4);
            color: ${textPrimary};
            border: ${borderWidth}px solid transparent;
            border-radius: ${radiusMd}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
        QPushButton[tagChip="true"][globalTag="true"], QToolButton[tagChip="true"][globalTag="true"] {
            border-color: ${accent};
        }
        QPushButton[tagChip="true"]:enabled:hover, QToolButton[tagChip="true"]:enabled:hover {
            background: ${stateHover};
        }
        QToolButton[tagChip="true"]:checked,
        QToolButton[tagChip="true"]:enabled:checked:hover { background: ${stateSelected}; }
        QPushButton[tagChip="true"]:focus, QToolButton[tagChip="true"]:focus { color: ${accent}; }
    )").arg(background.red()).arg(background.green()).arg(background.blue()).arg(background.alpha());
    return style;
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
    for (const auto &[label, foreground, background, icon, border] : chips) {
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
        painter.setBrush(background);
        if (border.isValid()) {
            const int stroke = Theme::metric("borderWidth");
            const qreal inset = stroke / 2.0;
            painter.setPen(QPen(border, stroke));
            painter.drawRoundedRect(QRectF(chip).adjusted(inset, inset, -inset, -inset), radius, radius);
        } else {
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(chip, radius, radius);
        }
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
