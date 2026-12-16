#ifndef DESKTOP_LEARNINGUI_H
#define DESKTOP_LEARNINGUI_H

#include "Theme.h"

#include <QProgressBar>

#include <optional>

class ApiClient;
class QComboBox;
struct Flashcard;
struct FlashcardRetentionClass;
struct Metadata;

void showFlashcardCreateDialog(QWidget *parent, ApiClient &apiClient, std::optional<int> nodeId);
void showFlashcardEditDialog(QWidget *parent, ApiClient &apiClient, const Flashcard &flashcard);
QString formatFlashcardRetention(const FlashcardRetentionClass &level);
void addFlashcardRetentionOptions(QComboBox &combo, const Metadata &metadata);

inline QString flashcardSessionTitle(const qint64 cardCount) {
    return cardCount == 1 ? QStringLiteral("1 Lernkarte geübt")
                          : QStringLiteral("%1 Lernkarten geübt").arg(cardCount);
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

#endif // DESKTOP_LEARNINGUI_H
