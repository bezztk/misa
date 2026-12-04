#ifndef DESKTOP_COVERCARD_H
#define DESKTOP_COVERCARD_H

#include "Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionViewItem>

inline constexpr QSize coverCardImageSize{180, 270};
inline constexpr QSize coverCardSize{coverCardImageSize.width(), coverCardImageSize.height() + 98};
inline constexpr QSize coverCardGridSize = coverCardSize + QSize(16, 16);
inline constexpr int coverCardTextFlags = Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine;

inline QRect coverCardTextArea(const QPoint &origin) {
    return QRect(origin, coverCardSize).adjusted(10, coverCardImageSize.height(), -10, 0);
}

inline void paintCoverCard(
    QPainter &painter,
    const QStyleOptionViewItem &option,
    const QPixmap &image,
    const QIcon &placeholder,
    const QString &title,
    const QString &caption
) {
    const QRect card(option.rect.topLeft(), coverCardSize);
    const QRect cover(card.topLeft(), coverCardImageSize);
    const QRect textArea = coverCardTextArea(card.topLeft());
    QPainterPath outline;
    const int radius = Theme::metric("radiusMd");
    outline.addRoundedRect(card, radius, radius);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setClipPath(outline, Qt::IntersectClip);
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    painter.fillRect(card, Theme::color(hovered ? "stateHover" : "surfaceRaised"));
    painter.fillRect(cover, Theme::color("surfaceInput"));

    if (image.isNull()) {
        const QRect icon(cover.center() - QPoint(16, 16), QSize(32, 32));
        placeholder.paint(&painter, icon, Qt::AlignCenter, QIcon::Disabled);
    } else {
        QRect source(QPoint(), cover.size().scaled(image.size(), Qt::KeepAspectRatio));
        source.moveCenter(image.rect().center());
        painter.drawPixmap(cover, image, source);
    }

    QFont titleFont = option.font;
    titleFont.setPixelSize(Theme::metric("fontTitle"));
    titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    painter.setFont(titleFont);
    painter.setPen(Theme::color("textPrimary"));
    painter.drawText(QRect(textArea.left(), textArea.top() + 7, textArea.width(), 21),
        coverCardTextFlags, QFontMetrics(titleFont).elidedText(title.simplified(), Qt::ElideRight, textArea.width()));

    QFont captionFont = option.font;
    captionFont.setPixelSize(Theme::metric("fontCaption"));
    painter.setFont(captionFont);
    painter.setPen(Theme::color("textSecondary"));
    painter.drawText(QRect(textArea.left(), textArea.top() + 29, textArea.width(), 17),
        coverCardTextFlags, QFontMetrics(captionFont).elidedText(caption, Qt::ElideRight, textArea.width()));

    if (option.state.testFlag(QStyle::State_HasFocus)) {
        painter.setPen(QPen(Theme::color("borderFocus"), Theme::metric("borderWidth")));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(outline);
    }
    painter.restore();
}

#endif // DESKTOP_COVERCARD_H
