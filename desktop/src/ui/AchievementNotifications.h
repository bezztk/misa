#ifndef DESKTOP_ACHIEVEMENTNOTIFICATIONS_H
#define DESKTOP_ACHIEVEMENTNOTIFICATIONS_H

#include <QFrame>
#include <QIcon>
#include <QQueue>

class AnimationOverlay;
class QGraphicsOpacityEffect;
class QLabel;
class QSequentialAnimationGroup;

class AchievementNotifications final : public QFrame {
public:
    explicit AchievementNotifications(QWidget &window);
    void enqueue(QIcon icon, QString title, QString detail);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Notification {
        QIcon icon;
        QString title;
        QString detail;
    };

    void showNext();
    void showNotification();
    void positionNotification();
    void finishPresentation();

    QLabel *iconLabel;
    QLabel *titleLabel;
    QLabel *detailLabel;
    QGraphicsOpacityEffect *opacity;
    QSequentialAnimationGroup *animation;
    AnimationOverlay *celebration;
    QQueue<Notification> pending;
    qreal slideRemaining = 1.0;
    bool presenting = false;
};

#endif // DESKTOP_ACHIEVEMENTNOTIFICATIONS_H
