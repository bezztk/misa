#ifndef DESKTOP_LEARNINGVIEW_H
#define DESKTOP_LEARNINGVIEW_H

#include <array>

#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include "../api/ApiClient.h"

class QHideEvent;
class QLabel;
class QListWidget;
class QMenu;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QShortcut;
class QShowEvent;
class QStackedWidget;

class LearningView : public QWidget {
public:
    explicit LearningView(ApiClient &apiClient, QWidget* parent = nullptr);
    void refreshMetadata();
    void openCreateFlashcardDialog();
    void reloadFlashcards();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct RatingControl {
        QPushButton *button;
        QShortcut *shortcut;
    };

    std::vector<FlashcardReviewQueueItem> flashcards;
    std::size_t currentIndex = 0;
    QStackedWidget* screens;
    QWidget* startScreen;
    QWidget* sessionScreen;
    QLabel* dueCountLabel;
    QLabel* dueCaptionLabel;
    QWidget* sessionHistoryPanel;
    QListWidget* sessionHistory;
    QLabel* remainingLabel;
    QLabel* sessionCountdown;
    QProgressBar* progress;
    QScrollArea* cardScrollArea;
    QLabel* front;
    QLabel* hint;
    QLabel* back;
    QPushButton* revealHint;
    QPushButton* revealAnswer;
    QShortcut* hintShortcut;
    QShortcut* answerShortcut;
    QMenu* metadataMenu;
    std::array<QLabel *, 5> metadataValues;
    QWidget* ratingWidget;
    std::array<RatingControl, 4> ratingControls;
    QPushButton* startButton;
    QWidget* learningCard;
    QPushButton* commentButton;

    QWidget *createStartScreen();
    QWidget *createSessionScreen();
    void startSession();
    void endSession(bool inactive = false);
    void updateSessionCountdown();
    void showSessionHistory(const std::vector<FlashcardSession> &sessions);
    void showStartScreen();
    void showCurrentFlashcard();
    void showHint();
    void showAnswer();
    void rateFlashcard(FlashcardRating);
    void updateSessionActions();
    void updateMetadata();
    void showCurrentComments();
    void updateCommentButton();

    ApiClient &apiClient;
    std::optional<int> sessionId;
    bool ratingPending = false;

    QTimer sessionTimer;
    QElapsedTimer flashcardElapsed;
    QDateTime flashcardShownAt;
    QDateTime answerOpenedAt;
};


#endif //DESKTOP_LEARNINGVIEW_H
