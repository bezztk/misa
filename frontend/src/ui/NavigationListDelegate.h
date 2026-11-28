#ifndef FRONTEND_NAVIGATIONLISTDELEGATE_H
#define FRONTEND_NAVIGATIONLISTDELEGATE_H

#include "ListUi.h"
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
        paintListItemState(*painter, row, option);
        painter->fillRect(row, index.data(Qt::BackgroundRole).value<QBrush>());
        if (option.state.testFlag(QStyle::State_Selected)) {
            painter->fillRect(QRect(row.topLeft(), QSize(Theme::metric("selectionMarkerWidth"), row.height())),
                              Theme::color("accent"));
        }

        const int inset = Theme::metric("spaceLg");
        const int gap = Theme::metric("spaceMd");
        QRect textRect = row.adjusted(inset, 0, -inset, 0);
        const int iconSize = Theme::metric("iconNavigation");
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        if (!icon.isNull()) {
            const QRect iconRect(
                textRect.left(), row.top() + (row.height() - iconSize) / 2,
                iconSize, iconSize
            );
            icon.paint(painter, iconRect);
            textRect.adjust(iconSize + gap, 0, 0, 0);
        }

        const QString count = index.data(CountRole).toString();
        auto countFont = option.font;
        countFont.setPixelSize(Theme::metric("fontCaption"));
        const int countWidth = QFontMetrics(countFont).horizontalAdvance(count);
        const QRect countRect(textRect.right() + 1 - countWidth, row.top(), countWidth, row.height());
        painter->setFont(countFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(countRect, Qt::AlignRight | Qt::AlignVCenter, count);

        textRect.setRight(countRect.left() - gap);
        painter->setFont(option.font);
        painter->setPen(option.palette.text().color());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
            option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, textRect.width()));
        painter->restore();
    }
};

#endif // FRONTEND_NAVIGATIONLISTDELEGATE_H
