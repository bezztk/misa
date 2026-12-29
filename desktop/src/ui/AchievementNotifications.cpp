#include "AchievementNotifications.h"
#include "AnimationOverlay.h"
#include "SoundFeedback.h"
#include "Theme.h"
#include "resources/Animations.h"

#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr int notificationWidth = 340;
constexpr QSize celebrationSize(280, 210);
constexpr int slideMs = 280;
constexpr int displayMs = 4'000;
constexpr int fadeMs = 320;

int notificationPanelWidth(const int windowWidth, const int margin) {
    return qBound(1, windowWidth - 2 * margin, notificationWidth);
}

QRect celebrationPlacement(const QRect &, const QRect &window) {
    const int margin = Theme::metric("spaceXl");
    const int notificationLeft = window.width() - margin - notificationPanelWidth(window.width(), margin);
    const int availableWidth = qMax(0, notificationLeft - Theme::metric("spaceSm"));
    const int width = qMin(celebrationSize.width(), availableWidth);
    const int preferredLeft = qRound(window.width() * 0.57) - width / 2;
    return QRect(qBound(0, preferredLeft, availableWidth - width), 0, width, window.height());
}
}

AchievementNotifications::AchievementNotifications(QWidget &window)
    : QFrame(&window), iconLabel(new QLabel(this)), titleLabel(new QLabel(this)), detailLabel(new QLabel(this)),
      opacity(new QGraphicsOpacityEffect(this)), animation(new QSequentialAnimationGroup(this)),
      celebration(new AnimationOverlay(window, window, {
          .files = Animations::cheerleader,
          .maximumSize = celebrationSize,
          .placement = celebrationPlacement,
      })) {
    setObjectName("achievementNotification");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);

    titleLabel->setObjectName("achievementTitle");
    titleLabel->setTextFormat(Qt::PlainText);
    detailLabel->setObjectName("achievementDetail");
    detailLabel->setTextFormat(Qt::PlainText);
    detailLabel->setWordWrap(true);

    auto *text = new QVBoxLayout;
    text->setSpacing(Theme::metric("spaceXs"));
    text->addWidget(titleLabel);
    text->addWidget(detailLabel);

    auto *row = new QHBoxLayout(this);
    const int horizontalInset = Theme::metric("spaceLg");
    const int verticalInset = Theme::metric("spaceMd");
    row->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
    row->setSpacing(Theme::metric("spaceMd"));
    row->addWidget(iconLabel, 0, Qt::AlignVCenter);
    row->addLayout(text, 1);

    setStyleSheet(Theme::style(Theme::achievementNotification));
    setGraphicsEffect(opacity);
    hide();
    window.installEventFilter(this);

    auto *slide = new QVariantAnimation(animation);
    slide->setStartValue(1.0);
    slide->setEndValue(0.0);
    slide->setDuration(slideMs);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    connect(slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        slideRemaining = value.toReal();
        positionNotification();
    });
    animation->addAnimation(slide);
    animation->addPause(displayMs);

    auto *fade = new QPropertyAnimation(opacity, "opacity", animation);
    fade->setStartValue(1.0);
    fade->setEndValue(0.0);
    fade->setDuration(fadeMs);
    fade->setEasingCurve(QEasingCurve::InOutCubic);
    animation->addAnimation(fade);
    connect(animation, &QSequentialAnimationGroup::finished, this, [this] {
        hide();
        finishPresentation();
    });
    connect(celebration, &AnimationOverlay::finished, this, &AchievementNotifications::finishPresentation);
}

void AchievementNotifications::enqueue(QIcon icon, QString title, QString detail) {
    pending.enqueue({std::move(icon), std::move(title), std::move(detail)});
    showNext();
}

void AchievementNotifications::showNext() {
    if (presenting || pending.isEmpty()) return;

    presenting = true;
    SoundFeedback::instance().playAchievement([notification = QPointer<AchievementNotifications>(this)] {
        if (!notification) return false;
        notification->showNotification();
        return true;
    });
}

void AchievementNotifications::showNotification() {
    const auto notification = pending.dequeue();
    iconLabel->setPixmap(notification.icon.pixmap(Theme::iconSize("iconNavigation")));
    titleLabel->setText(notification.title);
    detailLabel->setText(notification.detail);

    slideRemaining = 1.0;
    opacity->setOpacity(1.0);
    positionNotification();
    show();
    animation->start();
    celebration->play();
    raise();
}

void AchievementNotifications::positionNotification() {
    const auto &window = *parentWidget();
    const int margin = Theme::metric("spaceXl");
    const int panelWidth = notificationPanelWidth(window.width(), margin);
    const int panelHeight = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(panelWidth)
                                                        : layout()->sizeHint().height();
    const int offset = qRound((panelWidth + margin) * slideRemaining);
    setGeometry(window.width() - margin - panelWidth + offset,
                qMax(0, window.height() - margin - panelHeight), panelWidth, panelHeight);
}

void AchievementNotifications::finishPresentation() {
    if (animation->state() != QAbstractAnimation::Stopped || celebration->isPlaying()) return;

    presenting = false;
    showNext();
}

bool AchievementNotifications::eventFilter(QObject *watched, QEvent *event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize && !isHidden()) {
        positionNotification();
    }
    return QFrame::eventFilter(watched, event);
}
