#ifndef DESKTOP_FLOWLAYOUT_H
#define DESKTOP_FLOWLAYOUT_H

#include "Theme.h"

#include <QLayout>
#include <QList>

class FlowLayout final : public QLayout {
public:
    explicit FlowLayout(QWidget *parent = nullptr) : QLayout(parent) {
        setContentsMargins(0, 0, 0, 0);
        setSpacing(Theme::metric("spaceSm"));
    }

    ~FlowLayout() override {
        qDeleteAll(items);
    }

    void setRowSpacing(int value) {
        rowSpacing = value;
        invalidate();
    }

    void addItem(QLayoutItem *item) override {
        items.append(item);
        invalidate();
    }

    int count() const override { return static_cast<int>(items.size()); }
    QLayoutItem *itemAt(int index) const override { return items.value(index); }
    QLayoutItem *takeAt(int index) override {
        if (index < 0 || index >= count()) {
            return nullptr;
        }
        auto *item = items.takeAt(index);
        invalidate();
        return item;
    }

    QSize sizeHint() const override {
        QSize hint(0, 0);
        for (const auto *item : items) {
            hint = hint.expandedTo(item->sizeHint());
        }
        return hint;
    }

    QSize minimumSize() const override {
        QSize minimum(0, 0);
        for (const auto *item : items) {
            minimum = minimum.expandedTo(item->minimumSize());
        }
        return minimum;
    }

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
    void setGeometry(const QRect &bounds) override {
        QLayout::setGeometry(bounds);
        arrange(bounds, true);
    }

private:
    int arrange(const QRect &bounds, const bool placeItems) const {
        const int rowGap = rowSpacing >= 0 ? rowSpacing : spacing();
        int x = 0;
        int y = 0;
        int rowHeight = 0;
        for (auto *item : items) {
            if (item->isEmpty()) continue;
            const QSize hint = item->sizeHint();
            const int width = qBound(1, hint.width(), qMax(1, bounds.width()));
            const int height = qMax(hint.height(), item->heightForWidth(width));
            if (x > 0 && x + width > bounds.width()) {
                x = 0;
                y += rowHeight + rowGap;
                rowHeight = 0;
            }
            if (placeItems) {
                item->setGeometry(QRect(bounds.topLeft() + QPoint(x, y), QSize(width, height)));
            }
            x += width + spacing();
            rowHeight = qMax(rowHeight, height);
        }
        return y + rowHeight;
    }

    QList<QLayoutItem *> items;
    int rowSpacing = -1;
};

#endif // DESKTOP_FLOWLAYOUT_H
