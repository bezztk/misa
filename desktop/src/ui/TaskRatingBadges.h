#ifndef DESKTOP_TASKRATINGBADGES_H
#define DESKTOP_TASKRATINGBADGES_H

#include <QMetaType>
#include <QStringList>
#include <vector>

class QFont;
class QPainter;
class QRect;
class QWidget;
struct Metadata;
struct Task;

class TaskRatingBadges {
public:
    TaskRatingBadges() = default;
    TaskRatingBadges(const Metadata &metadata, const Task &task);

    bool isEmpty() const { return badges.empty(); }
    QStringList labels() const;
    int preferredWidth(const QFont &font) const;
    void paint(QPainter &painter, const QRect &row) const;
    QWidget *createStack(QWidget *parent) const;

private:
    struct Badge {
        int level;
        QString text;
    };

    static void paintBadge(QPainter &painter, const QRect &rect, const Badge &badge);
    std::vector<Badge> badges;
};

Q_DECLARE_METATYPE(TaskRatingBadges)

#endif // DESKTOP_TASKRATINGBADGES_H
