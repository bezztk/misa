#ifndef FRONTEND_LEARNINGUI_H
#define FRONTEND_LEARNINGUI_H

#include "Theme.h"

#include <QIcon>
#include <QPainter>
#include <QProgressBar>

inline QString flashcardSessionTitle(const qint64 cardCount) {
    return cardCount == 1 ? QStringLiteral("1 Lernkarte geübt")
                          : QStringLiteral("%1 Lernkarten geübt").arg(cardCount);
}

inline const QIcon &flashcardSessionIcon() {
    static const QIcon icon = [] {
        QPixmap pixmap(":/assets/icons/features/layers.png");
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), Theme::color("flashcardSessionAccent"));
        painter.end();
        return QIcon(pixmap);
    }();
    return icon;
}

inline void configureLearningProgress(QProgressBar &progress) {
    progress.setAccessibleName("Sitzungsfortschritt");
    progress.setTextVisible(false);
    progress.setFixedHeight(Theme::metric("learningProgressHeight"));
    progress.setMinimumWidth(Theme::metric("learningProgressMinWidth"));
    progress.setMaximumWidth(Theme::metric("learningProgressMaxWidth"));
    progress.setStyleSheet(Theme::style(Theme::learningProgress));
}

inline void retainHiddenSpace(QWidget &widget) {
    auto policy = widget.sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    widget.setSizePolicy(policy);
}

#endif // FRONTEND_LEARNINGUI_H
