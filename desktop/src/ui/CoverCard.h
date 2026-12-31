#ifndef DESKTOP_COVERCARD_H
#define DESKTOP_COVERCARD_H

#include "EntityTitle.h"

#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionViewItem>
#include <QTextLayout>

inline constexpr QSize coverCardImageSize{180, 270};
inline constexpr int coverCardTitleLineHeight = 21;
inline constexpr int coverCardTextFlags = Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine;

struct CoverCardLayout {
    QSize imageSize = coverCardImageSize;
    int textHeight = 98;
    bool twoLineTitle = false;
    bool hoverOutline = false;

    constexpr int extraTitleHeight() const {
        return twoLineTitle ? coverCardTitleLineHeight : 0;
    }

    constexpr QSize size() const {
        return {imageSize.width(), imageSize.height() + textHeight + extraTitleHeight()};
    }

    constexpr QSize gridSize() const {
        return size() + QSize(16, 16);
    }
};

inline constexpr QSize coverCardSize = CoverCardLayout{}.size();
inline constexpr QSize coverCardGridSize = CoverCardLayout{}.gridSize();

inline QRect coverCardTextArea(const QPoint &origin, const CoverCardLayout &layout) {
    return QRect(origin, layout.size()).adjusted(10, layout.imageSize.height(), -10, 0);
}

inline void paintCoverCardTitle(QPainter &painter, QRect lineBounds, const QString &title, const bool twoLines) {
    const QString text = title.simplified();
    const QFontMetrics metrics(painter.font());
    if (!twoLines) {
        painter.drawText(lineBounds, coverCardTextFlags, metrics.elidedText(text, Qt::ElideRight, lineBounds.width()));
        return;
    }

    QTextLayout textLayout(text, painter.font(), painter.device());
    QTextOption textOption;
    textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    textLayout.setTextOption(textOption);
    textLayout.beginLayout();
    QTextLine firstLine = textLayout.createLine();
    if (firstLine.isValid()) {
        firstLine.setLineWidth(lineBounds.width());
    }
    textLayout.endLayout();
    if (!firstLine.isValid()) {
        return;
    }
    firstLine.draw(&painter, QPointF(lineBounds.left(), lineBounds.top() + (lineBounds.height() - firstLine.height()) / 2));
    const QString remaining = text.mid(firstLine.textLength()).trimmed();
    lineBounds.translate(0, coverCardTitleLineHeight);
    painter.drawText(lineBounds, coverCardTextFlags, metrics.elidedText(remaining, Qt::ElideRight, lineBounds.width()));
}

inline void paintCoverCard(
    QPainter &painter,
    const QStyleOptionViewItem &option,
    const QPixmap &image,
    const QIcon &placeholder,
    const QString &title,
    const QString &caption,
    const CoverCardLayout &layout = {},
    const QColor &titleColor = Theme::color("textPrimary"),
    const bool favorite = false
) {
    const QRect card(option.rect.topLeft(), layout.size());
    const QRect cover(card.topLeft(), layout.imageSize);
    const QRect textArea = coverCardTextArea(card.topLeft(), layout);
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
    painter.setPen(titleColor.isValid() ? titleColor : Theme::color("textPrimary"));
    const QRect titleBounds(textArea.left(), textArea.top() + 7, textArea.width(), coverCardTitleLineHeight);
    paintCoverCardTitle(painter, EntityTitle::paintFavorite(painter, titleBounds, favorite), title, layout.twoLineTitle);

    QFont captionFont = option.font;
    captionFont.setPixelSize(Theme::metric("fontCaption"));
    painter.setFont(captionFont);
    painter.setPen(Theme::color("textSecondary"));
    painter.drawText(QRect(textArea.left(), textArea.top() + 29 + layout.extraTitleHeight(), textArea.width(), 17),
        coverCardTextFlags, QFontMetrics(captionFont).elidedText(caption, Qt::ElideRight, textArea.width()));

    const bool focused = option.state.testFlag(QStyle::State_HasFocus);
    if (focused || (hovered && layout.hoverOutline)) {
        painter.setPen(QPen(Theme::color(focused ? "borderFocus" : "borderControl"), Theme::metric("borderWidth")));
        painter.setBrush(Qt::NoBrush);
        if (layout.hoverOutline) {
            painter.drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
        } else {
            painter.drawPath(outline);
        }
    }
    painter.restore();
}

#endif // DESKTOP_COVERCARD_H
