#ifndef FRONTEND_NAVIGATIONLISTDELEGATE_H
#define FRONTEND_NAVIGATIONLISTDELEGATE_H

#include "Theme.h"

#include <QIcon>
#include <QPainter>
#include <QStyledItemDelegate>

class NavigationListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int CountRole = Qt::UserRole + 1;

    void paint(
        QPainter *painter,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) const override {
        const QRect row(0, option.rect.top(), painter->viewport().width(), option.rect.height());
        painter->save();
        painter->fillRect(row, index.data(Qt::BackgroundRole).value<QBrush>());
        if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(row, Theme::color("navigationRowHover"));
        }
        if (option.state.testFlag(QStyle::State_Selected)) {
            painter->fillRect(QRect(row.topLeft(), QSize(Theme::metric("selectionMarkerWidth"), row.height())),
                              Theme::color("controlSelected"));
        }

        QRect textRect = row.adjusted(18, 0, -18, 0);
        const int iconSize = Theme::metric("iconNavigation");
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        if (!icon.isNull()) {
            const QRect iconRect(
                textRect.left(), row.top() + (row.height() - iconSize) / 2,
                iconSize, iconSize
            );
            icon.paint(painter, iconRect);
            textRect.adjust(iconSize + 12, 0, 0, 0);
        }

        const QString count = index.data(CountRole).toString();
        auto countFont = option.font;
        countFont.setPixelSize(Theme::metric("fontSmall"));
        const int countWidth = QFontMetrics(countFont).horizontalAdvance(count);
        const QRect countRect(textRect.right() + 1 - countWidth, row.top(), countWidth, row.height());
        QColor countColor = option.palette.text().color();
        countColor.setAlpha(175);
        painter->setFont(countFont);
        painter->setPen(countColor);
        painter->drawText(countRect, Qt::AlignRight | Qt::AlignVCenter, count);

        textRect.setRight(countRect.left() - 12);
        painter->setFont(option.font);
        painter->setPen(option.palette.text().color());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
            option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, textRect.width()));
        painter->restore();
    }
};

#endif // FRONTEND_NAVIGATIONLISTDELEGATE_H
