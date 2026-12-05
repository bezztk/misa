#include "TaskRatingBadges.h"
#include "Theme.h"
#include "../models/Metadata.h"
#include "../models/Task.h"

#include <QPainter>
#include <QWidget>
#include <algorithm>

namespace {
QFont badgeFont(QFont font) {
    font.setPixelSize(Theme::metric("fontCaption"));
    font.setWeight(Theme::fontWeight("fontWeightMedium"));
    return font;
}

int badgeWidth(const QFontMetrics &metrics, const QString &text) {
    return metrics.horizontalAdvance(text) + 2 * Theme::metric("spaceSm");
}
}

TaskRatingBadges::TaskRatingBadges(const Metadata &metadata, const Task &task) {
    const auto append = [this](const std::vector<MetadataItem> &levels, const std::optional<int> id) {
        if (!id) {
            return;
        }
        const auto level = std::ranges::find(levels, *id, &MetadataItem::id);
        if (level != levels.end()) {
            badges.push_back({level->id, *level->displayName});
        }
    };
    append(metadata.importanceLevels, task.importanceId);
    append(metadata.urgencyLevels, task.urgencyId);
}

QStringList TaskRatingBadges::labels() const {
    QStringList result;
    for (const auto &badge : badges) {
        result.append(badge.text);
    }
    return result;
}

int TaskRatingBadges::preferredWidth(const QFont &font) const {
    const QFontMetrics metrics(badgeFont(font));
    int width = 0;
    for (const auto &badge : badges) {
        width += badgeWidth(metrics, badge.text);
    }
    return badges.size() > 1 ? width + Theme::metric("spaceXs") : width;
}

void TaskRatingBadges::paintBadge(QPainter &painter, const QRect &rect, const Badge &badge) {
    if (rect.isEmpty()) {
        return;
    }
    const int radius = Theme::metric("radiusMd");
    const int inset = Theme::metric("spaceSm");
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::ratingBadgeBackground(badge.level));
    painter.drawRoundedRect(rect, radius, radius);
    painter.setPen(Theme::ratingBadgeText(badge.level));
    painter.drawText(rect.adjusted(inset, 0, -inset, 0), Qt::AlignVCenter | Qt::TextSingleLine,
        painter.fontMetrics().elidedText(badge.text, Qt::ElideRight, qMax(0, rect.width() - 2 * inset)));
}

void TaskRatingBadges::paint(QPainter &painter, const QRect &row) const {
    if (isEmpty()) {
        return;
    }
    painter.save();
    painter.setFont(badgeFont(painter.font()));
    const auto metrics = painter.fontMetrics();
    const int height = Theme::metric("ratingBadgeHeight");
    const int y = row.top() + (row.height() - height) / 2;
    const int gap = Theme::metric("spaceXs");
    int firstWidth = qMin(badgeWidth(metrics, badges.front().text), row.width());
    if (badges.size() == 2) {
        const int space = qMax(0, row.width() - gap);
        const int secondWidth = badgeWidth(metrics, badges.back().text);
        firstWidth = qMin(firstWidth, space - qMin(secondWidth, space / 2));
        paintBadge(painter, QRect(row.left() + firstWidth + gap, y,
            qMin(secondWidth, space - firstWidth), height), badges.back());
    }
    paintBadge(painter, QRect(row.left(), y, firstWidth, height), badges.front());
    painter.restore();
}

QWidget *TaskRatingBadges::createStack(QWidget *parent) const {
    class Stack final : public QWidget {
    public:
        Stack(const TaskRatingBadges &ratings, QWidget *parent) : QWidget(parent), ratings(ratings) {
            setFixedHeight(static_cast<int>(ratings.badges.size()) * Theme::metric("ratingBadgeRowHeight"));
            const auto description = ratings.labels().join('\n');
            setToolTip(description);
            setAccessibleName(description);
        }

    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter painter(this);
            painter.setFont(badgeFont(font()));
            const auto metrics = painter.fontMetrics();
            const int height = Theme::metric("ratingBadgeHeight");
            const int rowHeight = Theme::metric("ratingBadgeRowHeight");
            int y = (rowHeight - height) / 2;
            for (const auto &badge : ratings.badges) {
                paintBadge(painter, QRect(0, y, qMin(width(), badgeWidth(metrics, badge.text)), height), badge);
                y += rowHeight;
            }
        }

    private:
        TaskRatingBadges ratings;
    };

    return new Stack(*this, parent);
}
