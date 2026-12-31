#pragma once

#include "../models/Tag.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QLabel>
#include <QPainter>

#include <algorithm>

namespace EntityTitle {
inline const AssignedTag *rating(const AssignedTags &tags) {
    const auto tag = std::ranges::find_if(tags, &AssignedTag::isRating);
    return tag == tags.cend() ? nullptr : &*tag;
}

inline bool isFavorite(const AssignedTags &tags) {
    return std::ranges::contains(tags, QStringLiteral("favorite"), &AssignedTag::systemKey);
}

inline QColor ratingColor(const AssignedTags &tags) {
    if (const auto *tag = rating(tags)) {
        return tag->appearance.color;
    }
    return {};
}

inline QRect paintFavorite(QPainter &painter, QRect bounds, const bool favorite) {
    const int size = Theme::metric("iconSmall");
    const int gap = Theme::metric("spaceXs");
    if (favorite && bounds.width() > size + gap) {
        static const QIcon icon = Icons::get(Icons::Like);
        icon.paint(&painter, QRect(bounds.left(), bounds.top() + (bounds.height() - size) / 2, size, size));
        bounds.adjust(size + gap, 0, 0, 0);
    }
    return bounds;
}

inline void setLabel(QLabel &label, const QString &title, const AssignedTags &tags = {}) {
    const auto color = ratingColor(tags);
    const bool favorite = isFavorite(tags);
    label.setAccessibleName(favorite ? QString("Favorit · %1").arg(title) : title);
    if (!color.isValid() && !favorite) {
        label.setTextFormat(Qt::PlainText);
        label.setText(title);
        return;
    }

    QString text = title.toHtmlEscaped();
    if (color.isValid()) {
        text = QString("<span style=\"color: %1\">%2</span>").arg(color.name(), text);
    }
    if (favorite) {
        const int size = Theme::metric("iconStandard");
        text.prepend(QString("<img src=\"%1\" width=\"%2\" height=\"%2\">&nbsp;")
                     .arg(QString::fromLatin1(Icons::Like.path)).arg(size));
    }
    label.setTextFormat(Qt::RichText);
    label.setText(text);
}
}
