#ifndef FRONTEND_LEARNINGUI_H
#define FRONTEND_LEARNINGUI_H

#include "Theme.h"

#include <QProgressBar>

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
