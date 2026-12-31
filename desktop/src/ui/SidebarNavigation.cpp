#include "SidebarNavigation.h"

#include "ChipStyle.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTextBoundaryFinder>

namespace {

constexpr int entryIdRole = Qt::UserRole;
constexpr int countRole = Qt::UserRole + 1;
constexpr int initialRole = Qt::UserRole + 2;
constexpr int keepIconColorsRole = Qt::UserRole + 3;

QString firstLetter(const QString &label) {
    const QString name = label.trimmed();
    QTextBoundaryFinder boundary(QTextBoundaryFinder::Grapheme, name);
    const auto end = boundary.toNextBoundary();
    return end > 0 ? name.left(end).toUpper() : QString{};
}

void setCount(QListWidgetItem &item, const qint64 count) {
    item.setData(countRole, QString::number(count));
    item.setToolTip(QStringLiteral("%1 (%2)").arg(item.text()).arg(count));
    item.setData(Qt::AccessibleDescriptionRole,
                 count == 1 ? QStringLiteral("1 Eintrag") : QStringLiteral("%1 Einträge").arg(count));
}

class SidebarDelegate final : public QStyledItemDelegate {
public:
    explicit SidebarDelegate(SidebarNavigation &navigation)
        : QStyledItemDelegate(&navigation), navigation(navigation) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        const QRect row = option.rect;
        const int inset = Theme::metric("spaceMd");
        painter->save();
        if (!index.data(entryIdRole).isValid()) {
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(row.left() + inset, row.center().y(), row.right() - inset, row.center().y());
            painter->restore();
            return;
        }

        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const bool highlighted = selected || hovered;
        const QColor highlightText = Theme::color("sidebarHighlightText");
        const QColor labelColor = highlighted ? highlightText : Theme::color("textPrimary");
        if (selected) {
            painter->fillRect(row.left(), row.top(), Theme::metric("accentBorderWidth"), row.height(), highlightText);
        } else {
            paintListItemFocus(*painter, row, option);
        }

        const bool compact = navigation.isCompact();
        const int iconSize = Theme::metric("iconNavigation");
        const int iconInset = compact ? (row.width() - iconSize) / 2 : inset;
        const int hoverInset = hovered ? Theme::metric("spaceXs") : 0;
        const int iconLeft = row.left() + iconInset + hoverInset;
        const QRect iconRect(iconLeft, row.top() + (row.height() - iconSize) / 2, iconSize, iconSize);
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        if (icon.isNull()) {
            painter->setPen(labelColor);
            painter->setFont(option.font);
            painter->drawText(iconRect, Qt::AlignCenter, index.data(initialRole).toString());
        } else if (highlighted && !index.data(keepIconColorsRole).toBool()) {
            const auto pixmap = icon.pixmap(iconRect.size(), painter->device()->devicePixelRatioF());
            Icons::tinted(pixmap, labelColor).paint(painter, iconRect);
        } else {
            icon.paint(painter, iconRect);
        }

        if (!compact) {
            const int gap = Theme::metric("spaceSm");
            QRect labelRect = row.adjusted(iconRect.right() + 1 - row.left() + gap, 0, -inset, 0);
            const QString count = index.data(countRole).toString();
            if (!count.isEmpty()) {
                auto countFont = option.font;
                countFont.setPixelSize(Theme::metric("fontCaption"));
                const QFontMetrics countMetrics(countFont);
                const int width = countMetrics.horizontalAdvance(count) + 2 * ChipStyle::horizontalInset();
                const int height = countMetrics.height() + 2 * Theme::metric("spaceTight");
                const QRect countRect(labelRect.right() + 1 - width, row.top() + (row.height() - height) / 2,
                                      width, height);
                painter->setFont(countFont);
                if (highlighted) {
                    const ChipStyle::Chips chips{{count, highlightText, Theme::color("sidebarCountBackground"), {}}};
                    ChipStyle::paint(*painter, chips, countMetrics, countRect);
                } else {
                    painter->setPen(Theme::color("textSecondary"));
                    painter->drawText(countRect, Qt::AlignCenter, count);
                }
                labelRect.setRight(countRect.left() - gap);
            }
            painter->setFont(option.font);
            painter->setPen(labelColor);
            painter->drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, labelRect.width()));
        }
        painter->restore();
    }

private:
    const SidebarNavigation &navigation;
};

}

SidebarNavigation::SidebarNavigation(const QString &name, QWidget *parent) : QListWidget(parent) {
    setAccessibleName(name);
    QFont rowFont(Theme::value("fontFamily"));
    rowFont.setPixelSize(Theme::metric("fontTitle"));
    rowFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    setFont(rowFont);
    setFrameShape(QFrame::NoFrame);
    setStyleSheet(Theme::style(Theme::flatList));
    setViewportMargins(0, 0, 0, 0);
    setSpacing(0);
    setResizeMode(QListView::Adjust);
    setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setItemDelegate(new SidebarDelegate(*this));
    setCompact(false);

    connect(this, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem *item) {
        if (item && item->data(entryIdRole).isValid()) emit entryChanged(currentId());
    });
    connect(this, &QListWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        const auto *item = itemAt(position);
        if (item && item->data(entryIdRole).isValid()) {
            emit entryMenuRequested(item->data(entryIdRole).toInt(), viewport()->mapToGlobal(position));
        }
    });
}

void SidebarNavigation::setEntries(const std::vector<Entry> &entries) {
    const int previousId = currentId();
    const int scroll = verticalScrollBar()->value();
    const QSignalBlocker blocker(this);
    clear();
    const int rowHeight = Theme::metric("compactNavigationRowHeight");
    for (const auto &entry : entries) {
        if (entry.startsGroup && count() > 0) {
            auto *separator = new QListWidgetItem(this);
            separator->setFlags(Qt::NoItemFlags);
            separator->setSizeHint(QSize(0, Theme::metric("spaceSm") + 1));
        }
        auto *item = new QListWidgetItem(entry.icon, entry.label, this);
        item->setData(entryIdRole, entry.id);
        item->setData(initialRole, firstLetter(entry.label));
        item->setData(keepIconColorsRole, entry.keepIconColors);
        item->setSizeHint(QSize(0, rowHeight));
        if (entry.count) {
            setCount(*item, *entry.count);
        } else {
            item->setToolTip(entry.label);
        }
    }
    auto *selected = findEntry(previousId);
    setCurrentItem(selected ? selected : item(0));
    doItemsLayout();
    verticalScrollBar()->setValue(selected ? scroll : 0);
}

QListWidgetItem *SidebarNavigation::findEntry(const int id) const {
    for (int row = 0; row < count(); ++row) {
        auto *entry = item(row);
        const auto key = entry->data(entryIdRole);
        if (key.isValid() && key.toInt() == id) return entry;
    }
    return nullptr;
}

void SidebarNavigation::setEntryCount(const int id, const qint64 count) {
    if (auto *entry = findEntry(id)) setCount(*entry, count);
}

int SidebarNavigation::currentId() const {
    return currentItem() ? currentItem()->data(entryIdRole).toInt() : 0;
}

void SidebarNavigation::selectEntry(const int id) {
    if (auto *entry = findEntry(id)) {
        setCurrentItem(entry);
        scrollToItem(entry);
    }
}

void SidebarNavigation::setCompact(const bool compact) {
    this->compact = compact;
    setFixedWidth(Theme::metric(compact ? "compactNavigationWidth" : "navigationListWidth"));
    viewport()->update();
}
