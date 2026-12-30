#ifndef DESKTOP_LEARNINGVIEW_H
#define DESKTOP_LEARNINGVIEW_H

#include <array>

#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include "../api/ApiClient.h"

class QEvent;
class QHideEvent;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QShortcut;
class QShowEvent;
class QStackedWidget;
class QTreeWidget;

class LearningView : public QWidget {
public:
    explicit LearningView(ApiClient &apiClient, QWidget* parent = nullptr);
    void refreshMetadata();
    void openCreateFlashcardDialog();
    void reloadFlashcards();
    QWidget &queueWidget() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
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
    QWidget* metadataPanel;
    std::array<QLabel *, 5> metadataValues;
    QWidget* queuePanel;
    QListWidget* queueList;
    QLabel* upcomingStatus;
    QTreeWidget* upcomingList;
    QWidget* ratingWidget;
    std::array<RatingControl, 4> ratingControls;
    QPushButton* startButton;
    QWidget* learningCard;
    QPushButton* commentButton;

    QWidget *createQueuePanel();
    QWidget *createStartScreen();
    QWidget *createSessionScreen();
    void startSession();
    void endSession(bool inactive = false);
    void updateSessionCountdown();
    void showStartScreen();
    void showCurrentFlashcard();
    void showHint();
    void showAnswer();
    void rateFlashcard(FlashcardRating);
    void updateSessionActions();
    void updateQueuePanel(bool hasCurrentCard);
    void updateUpcomingRefresh();
    void reloadUpcomingFlashcards();
    void renderUpcomingFlashcards(const std::vector<UpcomingFlashcard> &cards);
    void updateMetadata();
    void showCurrentComments();
    void updateCommentButton();

    ApiClient &apiClient;
    std::optional<int> sessionId;
    bool ratingPending = false;

    QTimer sessionTimer;
    QTimer upcomingRefreshTimer;
    quint64 upcomingLoadSequence = 0;
    QElapsedTimer flashcardElapsed;
    QDateTime flashcardShownAt;
    QDateTime answerOpenedAt;
};


#endif //DESKTOP_LEARNINGVIEW_H
