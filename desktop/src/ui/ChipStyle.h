#pragma once

#include "../models/Tag.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QFontMetrics>
#include <QIcon>
#include <QList>
#include <QPainter>

#include <cmath>

namespace ChipStyle {

struct Chip {
    QString label;
    QColor foreground;
    QColor background;
    QIcon icon;
};

using Chips = QList<Chip>;

inline QColor tagBackground() {
    auto background = Theme::color("accent");
    background.setAlpha(48);
    return background;
}

inline QString tagLabel(const QString &name) {
    return QStringLiteral("#") + name;
}

inline QColor tagForeground(const QColor &background) {
    if (!background.isValid()) {
        return Theme::color("textPrimary");
    }

    const auto linear = [](const qreal channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(background.redF()) + 0.7152 * linear(background.greenF())
                          + 0.0722 * linear(background.blueF());
    return luminance >= 0.179 ? QColor(Qt::black) : QColor(Qt::white);
}

inline Chip tag(const AssignedTag &tag) {
    const auto &color = tag.appearance.color;
    return {tagLabel(tag.name), tagForeground(color), color.isValid() ? color : tagBackground(),
            tag.appearance.icon};
}

inline Chip phase(const QString &name) {
    return {QStringLiteral("#") + name, Theme::color("textPrimary"), tagBackground(), {}};
}

inline constexpr auto tagDisplayOrder = [](const auto &left, const auto &right) {
    return QString::localeAwareCompare(left.name.toCaseFolded(), right.name.toCaseFolded()) < 0;
};

inline QString tagButtonBaseStyle(const QColor &color, const int borderWidth) {
    static const QString style = Theme::style(R"(
        QPushButton[tagChip="true"], QToolButton[tagChip="true"] {
            background: %1;
            color: %2;
            border: %3px solid transparent;
            border-radius: ${radiusMd}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
    )");
    static const QColor background = tagBackground();
    static const QString defaultFill = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(background.red()).arg(background.green()).arg(background.blue()).arg(background.alpha());
    const QString fill = color.isValid() ? color.name() : defaultFill;
    return style.arg(fill, tagForeground(color).name()).arg(borderWidth);
}

inline QString tagButtonStyle(const QColor &color = {}) {
    const auto base = tagButtonBaseStyle(color, Theme::metric("borderWidth"));
    if (color.isValid()) {
        static const QString states = Theme::style(R"(
            QPushButton[tagChip="true"]:enabled:hover, QToolButton[tagChip="true"]:enabled:hover,
            QPushButton[tagChip="true"]:focus, QToolButton[tagChip="true"]:focus {
                border: ${borderWidth}px dashed %1;
            }
            QToolButton[tagChip="true"]:checked, QToolButton[tagChip="true"]:enabled:checked:hover {
                border: ${borderWidth}px solid %1;
            }
        )");
        return base + states.arg(tagForeground(color).name());
    }

    static const QString states = Theme::style(R"(
        QPushButton[tagChip="true"]:enabled:hover, QToolButton[tagChip="true"]:enabled:hover {
            background: ${stateHover};
        }
        QToolButton[tagChip="true"]:checked,
        QToolButton[tagChip="true"]:enabled:checked:hover { background: ${stateSelected}; }
        QPushButton[tagChip="true"]:focus, QToolButton[tagChip="true"]:focus { color: ${accent}; }
    )");
    return base + states;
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
        painter.setBrush(background);
        painter.setPen(Qt::NoPen);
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
