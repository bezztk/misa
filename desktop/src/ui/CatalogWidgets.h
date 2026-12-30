#pragma once

#include "Theme.h"

#include <QListWidget>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOption>
#include <QStyledItemDelegate>

#include <algorithm>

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

class CenteredCardGrid final : public QListWidget {
public:
    explicit CenteredCardGrid(QWidget *parent, const bool centerCards = true)
        : QListWidget(parent), centerCards(centerCards) {}

    void setVisibleCardCount(const int count) {
        visibleCardCount = count;
        updateCardMargins();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QListWidget::resizeEvent(event);
        updateCardMargins();
    }

private:
    void updateCardMargins() {
        const int cellWidth = gridSize().width();
        if (!centerCards || cellWidth <= 0) return;

        constexpr int maximumContentWidth = 1296;
        const int padding = Theme::metric("spaceLg");
        const QMargins currentMargins = viewportMargins();
        const int currentHorizontalMargins = currentMargins.left() + currentMargins.right();
        int widthForColumns = maximumViewportSize().width() + currentHorizontalMargins;
        const auto *bar = verticalScrollBar();
        // QListView reserves the as-needed scrollbar in its wrap width even while hidden.
        if (verticalScrollBarPolicy() == Qt::ScrollBarAsNeeded
            && !style()->pixelMetric(QStyle::PM_ScrollView_ScrollBarOverlap, nullptr, bar)) {
            widthForColumns -= style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar);
            if (style()->styleHint(QStyle::SH_ScrollView_FrameOnlyAroundContents, nullptr, this)) {
                QStyleOption option;
                option.initFrom(this);
                widthForColumns -= 2 * style()->pixelMetric(QStyle::PM_DefaultFrameWidth, &option, this);
            }
        }
        const int maxColumns = std::clamp(visibleCardCount, 1, qMax(1, maximumContentWidth / cellWidth));
        // Icon mode compares the cell endpoint with the inclusive right edge of the viewport.
        const int columns = std::clamp((widthForColumns - 2 * padding - 1) / cellWidth, 1, maxColumns);
        const int cardsWidth = columns * cellWidth;
        const int spareWidth = qMax(0, widthForColumns - cardsWidth - 1);
        const int visibleWidth = viewport()->width() + currentHorizontalMargins;
        const int left = std::clamp((visibleWidth - cardsWidth) / 2, 0, spareWidth);
        const QMargins margins(left, padding, spareWidth - left, 0);
        if (currentMargins != margins) setViewportMargins(margins);
    }

    const bool centerCards;
    int visibleCardCount = 0;
};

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
