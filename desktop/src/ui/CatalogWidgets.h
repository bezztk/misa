#pragma once

#include "Theme.h"

#include <QListWidget>
#include <QPainter>
#include <QResizeEvent>
#include <QStyledItemDelegate>

inline constexpr int catalogSidebarWidth = 196;
inline constexpr int catalogSidebarRowHeight = 40;

inline int catalogTileFooterHeight() {
    return Theme::metric("formActionHeight") + Theme::metric("spaceXs");
}

class CatalogSidebarRow final : public QStyledItemDelegate {
public:
    explicit CatalogSidebarRow(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        return {list.viewport()->width(), catalogSidebarRowHeight + (index.row() == 0 ? Theme::metric("spaceSm") : 0)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        const QRect row(0, option.rect.top(), list.viewport()->width(), catalogSidebarRowHeight);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        if (selected) {
            painter->fillRect(row, Theme::color("stateSelected"));
        } else if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(row, Theme::color("surfaceRaised"));
        }

        const int inset = Theme::metric("spaceMd");
        auto font = option.font;
        if (selected || index.row() == 0) font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(Theme::color(selected ? "textPrimary" : "textSecondary"));
        painter->drawText(row.adjusted(inset, 0, -inset, 0), Qt::AlignVCenter | Qt::AlignLeft, index.data().toString());
        painter->restore();
    }

private:
    QListWidget &list;
};

inline QListWidget *createCatalogSidebarList(QWidget *parent, const QString &name) {
    auto *list = new QListWidget(parent);
    list->setAccessibleName(name);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setResizeMode(QListView::Adjust);
    list->setMouseTracking(true);
    list->setStyleSheet(Theme::style(Theme::transparentListBackground));
    auto font = list->font();
    font.setPixelSize(Theme::metric("fontBody"));
    font.setWeight(Theme::fontWeight("fontWeightNormal"));
    list->setFont(font);
    list->setItemDelegate(new CatalogSidebarRow(*list));
    return list;
}

class CatalogGrid : public QListWidget {
public:
    explicit CatalogGrid(QWidget *parent, const QString &name) : QListWidget(parent) {
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setUniformItemSizes(true);
        setMouseTracking(true);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setFrameShape(QFrame::NoFrame);
        setMinimumWidth(145);
        setAccessibleName(name);
    }

    void updateGridSize() {
        const int available = qMax(1, viewport()->width() - 1);
        setGridSize(gridSizeForWidth(available));
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QListWidget::resizeEvent(event);
        updateGridSize();
    }

    virtual QSize gridSizeForWidth(const int available) const {
        const int columns = qMax(1, available / 176);
        const int cellWidth = available / columns;
        return {cellWidth, cellWidth + catalogTileFooterHeight()};
    }
};
