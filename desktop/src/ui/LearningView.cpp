#include "LearningView.h"
#include "resources/Icons.h"
#include "LearningUi.h"

#include "CommentUi.h"
#include "ContentEditor.h"
#include "DialogUtils.h"
#include "UiLocale.h"
#include "WorkspaceManager.h"

#include <algorithm>

#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {

constexpr int actionHeight = 56;
constexpr int ratingWidth = 170;
constexpr qint64 inactivityTimeoutMs = 10 * 60 * 1000;

struct RatingOption {
    const char *title;
    FlashcardRating rating;
    float FlashcardReviewPreview::*interval;
};

constexpr std::array<RatingOption, 4> ratingOptions{{
    {"Nochmal", FlashcardRating::Again, &FlashcardReviewPreview::again},
    {"Schwer", FlashcardRating::Hard, &FlashcardReviewPreview::hard},
    {"Gut", FlashcardRating::Good, &FlashcardReviewPreview::good},
    {"Einfach", FlashcardRating::Easy, &FlashcardReviewPreview::easy},
}};

constexpr std::array<const char *, 5> metadataCaptions{
    "Zustand", "Retention", "Stabilität", "Schwierigkeit", "Lernschritt"
};

QString formatInterval(const float days) {
    const double minutes = days * 24 * 60;

    if (minutes < 60) {
        return QString::number(qRound(minutes)) + " Min.";
    }

    if (minutes < 1440) {
        return QString::number(qRound(minutes / 60)) + " Std.";
    }

    return QString::number(qRound(days)) + " Tage";
}

QString flashcardStateName(const int state) {
    switch (state) {
        case 1: return "Neu";
        case 2: return "Lernen";
        case 3: return "Wiederholen";
        case 4: return "Erneut lernen";
        default: return "Unbekannt";
    }
}

QString retentionLevelText(const Metadata &metadata, const int id) {
    for (const FlashcardRetentionClass &level : metadata.flashcardRetentionClasses) {
        if (level.id == id) {
            return QString("%1 (%2 %)")
                .arg(level.displayName.value_or(level.name))
                .arg(qRound(level.desiredRetention * 100));
        }
    }

    return "#" + QString::number(id);
}

QString metricText(const std::optional<float> value) {
    return value ? QString::number(*value, 'f', 2) : "–";
}

} // namespace

QString formatFlashcardRetention(const FlashcardRetentionClass &level) {
    return QString("%1 – %2 %")
        .arg(level.displayName.value_or(level.name),
             germanUiLocale().toString(level.desiredRetention * 100, 'g', 4));
}

void showFlashcardCreateDialog(QWidget *parent, ApiClient &apiClient, const std::optional<int> nodeId) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Lernkarte erstellen");
    dialog.resize(540, 340);

    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *frontEdit = new ContentEditor(apiClient, {}, &dialog);
    auto *backEdit = new ContentEditor(apiClient, {}, &dialog);
    form->addRow("Front", frontEdit);
    form->addRow("Back", backEdit);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    buttons->button(QDialogButtonBox::Ok)->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    prepareFormDialog(dialog, *buttons);

    if (execDialog(dialog) != QDialog::Accepted) return;

    const QString front = frontEdit->toPlainText().trimmed();
    const QString back = backEdit->toPlainText().trimmed();
    if (!front.isEmpty() && !back.isEmpty()) {
        apiClient.createFlashcard(nodeId, front, back);
    }
}

void showFlashcardEditDialog(QWidget *parent, ApiClient &apiClient, const Flashcard &flashcard) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Lernkarte bearbeiten");
    dialog.resize(540, 340);

    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *retention = new QComboBox(&dialog);
    retention->setMinimumHeight(Theme::metric("formFieldHeight"));
    const auto loadRetentionClasses = [&apiClient, &flashcard, retention] {
        const int selectedId = retention->currentIndex() >= 0
            ? retention->currentData().toInt() : flashcard.retentionClassId;
        auto levels = apiClient.metadata().flashcardRetentionClasses;
        std::ranges::sort(levels, {}, &FlashcardRetentionClass::desiredRetention);
        retention->clear();
        for (const auto &level : levels) {
            retention->addItem(formatFlashcardRetention(level), level.id);
        }
        retention->setCurrentIndex(retention->findData(selectedId));
    };
    loadRetentionClasses();
    QObject::connect(&apiClient, &ApiClient::metadataReceived, &dialog, loadRetentionClasses);
    form->addRow("Erinnerungswahrscheinlichkeit", retention);
    auto *frontEdit = new ContentEditor(apiClient, flashcard.front, &dialog);
    auto *backEdit = new ContentEditor(apiClient, flashcard.back, &dialog);
    form->addRow("Front", frontEdit);
    form->addRow("Back", backEdit);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Fertig");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    prepareFormDialog(dialog, *buttons);
    execDialog(dialog, true);

    const int retentionClassId = retention->currentData().toInt();
    if (retention->currentIndex() >= 0 && retentionClassId != flashcard.retentionClassId) {
        apiClient.updateFlashcardField(
            flashcard.domainNodeId, flashcard.id, FlashcardField::RetentionClass, retentionClassId);
    }

    const QString front = frontEdit->toPlainText().trimmed();
    if (!front.isEmpty() && front != flashcard.front) {
        apiClient.updateFlashcardField(flashcard.domainNodeId, flashcard.id, FlashcardField::Front, front);
    }

    const QString back = backEdit->toPlainText().trimmed();
    if (!back.isEmpty() && back != flashcard.back) {
        apiClient.updateFlashcardField(flashcard.domainNodeId, flashcard.id, FlashcardField::Back, back);
    }
}

LearningView::LearningView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    setStyleSheet(Theme::style(Theme::learningSession));

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    screens = new QStackedWidget(this);
    outerLayout->addWidget(screens);

    startScreen = createStartScreen();
    sessionScreen = createSessionScreen();
    screens->addWidget(startScreen);
    screens->addWidget(sessionScreen);

    sessionTimer.setInterval(1000);
    connect(&sessionTimer, &QTimer::timeout, this, &LearningView::updateSessionCountdown);
    connect(&apiClient, &ApiClient::flashcardSessionsReceived, this, &LearningView::showSessionHistory);
    connect(&apiClient, &ApiClient::flashcardsReceived, this,
            [this](const std::vector<FlashcardReviewQueueItem> &receivedFlashcards) {
                if (sessionId) {
                    return;
                }
                flashcards = receivedFlashcards;
                currentIndex = 0;
                showStartScreen();
            });
    connect(&apiClient, &ApiClient::flashcardRated, this, [this] {
        ratingPending = false;
        ++currentIndex;
        if (screens->currentWidget() == startScreen || currentIndex >= flashcards.size()) {
            endSession();
        } else {
            showCurrentFlashcard();
        }
    });
    connect(&apiClient, &ApiClient::flashcardRatingFailed, this, [this] {
        ratingPending = false;
        if (screens->currentWidget() == startScreen) {
            endSession();
        } else {
            updateSessionCountdown();
            updateSessionActions();
        }
    });

    reloadFlashcards();
}

QWidget *LearningView::createStartScreen() {
    auto *screen = new QWidget(screens);
    auto *layout = new QGridLayout(screen);
    const int pageMargin = Theme::metric("spaceXl");
    layout->setContentsMargins(pageMargin, pageMargin, pageMargin, pageMargin);
    layout->setVerticalSpacing(0);
    layout->setRowStretch(0, 1);
    layout->setRowStretch(2, 1);

    auto *summary = new QWidget(screen);
    auto *summaryLayout = new QHBoxLayout(summary);
    summaryLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceLg"));
    summaryLayout->setSpacing(Theme::metric("spaceMd"));
    dueCountLabel = new QLabel(summary);
    dueCountLabel->setObjectName("learningDueCount");
    dueCaptionLabel = new QLabel(summary);
    dueCaptionLabel->setObjectName("learningDueCaption");
    summaryLayout->addWidget(dueCountLabel, 0, Qt::AlignVCenter);
    summaryLayout->addWidget(dueCaptionLabel, 0, Qt::AlignVCenter);

    startButton = new QPushButton("Lernen starten", screen);
    startButton->setObjectName("learningStart");
    startButton->setProperty("learningAction", true);
    startButton->setMinimumSize(184, 48);

    layout->addWidget(summary, 0, 0, Qt::AlignHCenter | Qt::AlignBottom);
    layout->addWidget(startButton, 1, 0, Qt::AlignCenter);

    sessionHistoryPanel = new QWidget(screen);
    sessionHistoryPanel->setMaximumWidth(460);
    sessionHistoryPanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    auto *historyLayout = new QVBoxLayout(sessionHistoryPanel);
    historyLayout->setContentsMargins(0, Theme::metric("spaceXl"), 0, 0);
    historyLayout->setSpacing(Theme::metric("spaceSm"));
    auto *historyTitle = new QLabel("Lernsessions", sessionHistoryPanel);
    historyTitle->setObjectName("learningMutedText");
    historyLayout->addWidget(historyTitle);
    sessionHistory = new QListWidget(sessionHistoryPanel);
    sessionHistory->setObjectName("learningHistory");
    sessionHistory->setAccessibleName("Abgeschlossene Lernsessions");
    sessionHistory->setSelectionMode(QAbstractItemView::NoSelection);
    sessionHistory->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sessionHistory->setIconSize(Theme::iconSize("iconNavigation"));
    sessionHistory->setSpacing(Theme::metric("spaceXs"));
    sessionHistory->setWordWrap(true);
    historyLayout->addWidget(sessionHistory, 1);
    layout->addWidget(sessionHistoryPanel, 2, 0, Qt::AlignHCenter);
    sessionHistoryPanel->hide();

    connect(startButton, &QPushButton::clicked, this, &LearningView::startSession);
    return screen;
}

QWidget *LearningView::createSessionScreen() {
    auto *screen = new QWidget(screens);
    screen->setFocusPolicy(Qt::ClickFocus);
    auto *layout = new QVBoxLayout(screen);
    const int pageMargin = Theme::metric("spaceXl");
    layout->setContentsMargins(pageMargin, pageMargin, pageMargin, pageMargin);
    layout->setSpacing(Theme::metric("spaceMd"));

    auto *header = new QGridLayout();
    header->setColumnStretch(0, 1);
    header->setColumnStretch(2, 1);
    header->setHorizontalSpacing(Theme::metric("spaceMd"));

    remainingLabel = new QLabel(screen);
    header->addWidget(remainingLabel, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);

    progress = new QProgressBar(screen);
    configureLearningProgress(*progress);
    header->addWidget(progress, 0, 1, Qt::AlignVCenter);

    auto *headerActions = new QHBoxLayout();
    headerActions->addStretch();
    const int headerActionHeight = Theme::metric("formFieldHeight");
    commentButton = new QPushButton(screen);
    commentButton->setProperty("learningAction", true);
    commentButton->setMinimumHeight(headerActionHeight);
    commentButton->setIcon(Icons::get(Icons::Comments));
    commentButton->setToolTip("Kommentare anzeigen");
    commentButton->setAccessibleName("Kommentare anzeigen");
    headerActions->addWidget(commentButton);
    connect(commentButton, &QPushButton::clicked, this, &LearningView::showCurrentComments);

    auto *infoButton = new QToolButton(screen);
    infoButton->setObjectName("learningInfo");
    infoButton->setProperty("learningAction", true);
    infoButton->setFixedSize(headerActionHeight, headerActionHeight);
    infoButton->setIcon(style()->standardIcon(QStyle::SP_MessageBoxInformation));
    infoButton->setIconSize(Theme::iconSize("iconAction"));
    infoButton->setToolTip("Karteninformationen");
    infoButton->setAccessibleName("Karteninformationen");
    infoButton->setPopupMode(QToolButton::InstantPopup);
    metadataMenu = new QMenu(infoButton);
    metadataMenu->setObjectName("learningMetadataPopup");
    auto *metadataAction = new QWidgetAction(metadataMenu);
    auto *metadata = new QWidget(metadataMenu);
    auto *metadataLayout = new QGridLayout(metadata);
    metadataLayout->setContentsMargins(Theme::metric("spaceLg"), Theme::metric("spaceSm"),
        Theme::metric("spaceLg"), Theme::metric("spaceSm"));
    metadataLayout->setHorizontalSpacing(Theme::metric("spaceXl"));
    for (std::size_t i = 0; i < metadataCaptions.size(); ++i) {
        auto *caption = new QLabel(metadataCaptions[i], metadata);
        caption->setObjectName("learningMutedText");
        metadataValues[i] = new QLabel(metadata);
        metadataValues[i]->setTextFormat(Qt::PlainText);
        const int row = static_cast<int>(i);
        metadataLayout->addWidget(caption, row, 0);
        metadataLayout->addWidget(metadataValues[i], row, 1);
    }
    metadataAction->setDefaultWidget(metadata);
    metadataMenu->addAction(metadataAction);
    infoButton->setMenu(metadataMenu);
    headerActions->addWidget(infoButton);

    auto *endButton = new QPushButton("Lernen beenden", screen);
    endButton->setObjectName("learningEnd");
    endButton->setProperty("learningAction", true);
    endButton->setMinimumSize(144, headerActionHeight);
    sessionCountdown = new QLabel(screen);
    sessionCountdown->setObjectName("learningMutedText");
    sessionCountdown->setAlignment(Qt::AlignRight);
    headerActions->addWidget(endButton);
    connect(endButton, &QPushButton::clicked, this, [this] { endSession(); });
    header->addLayout(headerActions, 0, 2);
    header->addWidget(sessionCountdown, 1, 2);
    layout->addLayout(header);

    cardScrollArea = new QScrollArea(screen);
    cardScrollArea->setObjectName("learningCardScroll");
    cardScrollArea->setFrameShape(QFrame::NoFrame);
    cardScrollArea->setWidgetResizable(true);
    cardScrollArea->setMaximumWidth(Theme::metric("learningCardWidth"));

    learningCard = new QWidget();
    auto *cardLayout = new QVBoxLayout(learningCard);
    cardLayout->setContentsMargins(Theme::metric("spaceMd"), Theme::metric("spaceSm"),
        Theme::metric("spaceMd"), Theme::metric("spaceSm"));
    auto *fields = new QGridLayout;
    fields->setVerticalSpacing(Theme::metric("spaceMd"));

    front = new QLabel(learningCard);
    front->setObjectName("learningQuestion");
    hint = new QLabel(learningCard);
    hint->setObjectName("learningHint");
    hint->setTextFormat(Qt::PlainText);
    back = new QLabel(learningCard);
    back->setObjectName("learningAnswer");
    for (auto *label : {front, hint, back}) {
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
    }

    revealHint = new QPushButton("Hinweis anzeigen (I)", learningCard);
    revealAnswer = new QPushButton("Antwort anzeigen (Leertaste)", learningCard);
    for (auto *button : {revealHint, revealAnswer}) {
        button->setProperty("learningAction", true);
        button->setMinimumSize(184, 48);
    }
    fields->addWidget(front, 0, 0);
    fields->addWidget(hint, 1, 0);
    fields->addWidget(revealHint, 1, 0, Qt::AlignCenter);
    fields->addWidget(back, 2, 0);
    fields->addWidget(revealAnswer, 2, 0, Qt::AlignCenter);
    cardLayout->addStretch(1);
    cardLayout->addLayout(fields);
    cardLayout->addStretch(2);

    cardScrollArea->setWidget(learningCard);
    learningCard->setAutoFillBackground(false);
    cardScrollArea->viewport()->setAutoFillBackground(false);
    auto *cardBand = new QHBoxLayout;
    cardBand->addStretch();
    cardBand->addWidget(cardScrollArea, 24);
    cardBand->addStretch();
    layout->addLayout(cardBand, 1);

    learningCard->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(learningCard, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &position) {
                if (currentIndex >= flashcards.size()) {
                    return;
                }
                QMenu menu(learningCard);
                QAction *commentsAction = menu.addAction(
                    Icons::get(Icons::Comments),
                    "Kommentare anzeigen"
                );
                if (menu.exec(learningCard->mapToGlobal(position)) == commentsAction) {
                    showCurrentComments();
                }
            });

    const auto makeShortcut = [screen](const Qt::Key key, QPushButton *button) {
        auto *shortcut = new QShortcut(QKeySequence(key), screen);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        shortcut->setAutoRepeat(false);
        shortcut->setEnabled(false);
        connect(shortcut, &QShortcut::activated, button, &QPushButton::click);
        return shortcut;
    };
    hintShortcut = makeShortcut(Qt::Key_I, revealHint);
    answerShortcut = makeShortcut(Qt::Key_Space, revealAnswer);
    connect(revealHint, &QPushButton::clicked, this, &LearningView::showHint);
    connect(revealAnswer, &QPushButton::clicked, this, &LearningView::showAnswer);

    ratingWidget = new QWidget(screen);
    auto *ratingLayout = new QHBoxLayout(ratingWidget);
    ratingLayout->setContentsMargins(0, 0, 0, 0);
    ratingLayout->setSpacing(Theme::metric("spaceMd"));
    ratingLayout->addStretch();
    constexpr std::array keys{Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4};
    for (std::size_t i = 0; i < ratingOptions.size(); ++i) {
        auto *button = new QPushButton(ratingWidget);
        button->setProperty("learningAction", true);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        button->setFixedHeight(actionHeight);
        button->setMaximumWidth(ratingWidth);
        ratingLayout->addWidget(button, 8);
        ratingControls[i] = {button, makeShortcut(keys[i], button)};
        connect(button, &QPushButton::clicked, this, [this, rating = ratingOptions[i].rating] {
            rateFlashcard(rating);
        });
    }
    ratingLayout->addStretch();
    ratingWidget->setFixedHeight(actionHeight);
    retainHiddenSpace(*ratingWidget);
    ratingWidget->hide();
    layout->addWidget(ratingWidget);

    return screen;
}

void LearningView::openCreateFlashcardDialog() {
    showFlashcardCreateDialog(this, apiClient, std::nullopt);
}

void LearningView::reloadFlashcards() {
    if (isVisible()) {
        apiClient.getFlashcardSessions();
    }
    if (sessionId) {
        return;
    }

    if (flashcards.empty()) {
        showStartScreen();
    }
    apiClient.getDueFlashcards();
}

void LearningView::startSession() {
    startButton->setEnabled(false);
    apiClient.startFlashcardSession(*this, [this](const std::optional<int> id) {
        sessionId = id;
        if (!sessionId) {
            startButton->setEnabled(true);
        } else if (isVisible() && currentIndex < flashcards.size()) {
            showCurrentFlashcard();
        } else {
            endSession();
        }
    });
}

void LearningView::endSession(const bool inactive) {
    if (!sessionId) {
        return;
    }

    sessionTimer.stop();
    showStartScreen();
    if (ratingPending) {
        return;
    }

    apiClient.endFlashcardSession(*sessionId, inactive);
    sessionId.reset();
    startButton->setEnabled(true);
}

void LearningView::updateSessionCountdown() {
    const auto remaining = std::max<qint64>(0, inactivityTimeoutMs - flashcardElapsed.elapsed());
    const auto seconds = static_cast<int>((remaining + 999) / 1000);
    const QString time = QTime(0, 0).addSecs(seconds).toString("m:ss");
    sessionCountdown->setText(QString("Automatisches Ende in %1").arg(time));

    if (remaining == 0 && !ratingPending) {
        endSession(true);
    }
}

void LearningView::showSessionHistory(const std::vector<FlashcardSession> &sessions) {
    sessionHistory->clear();
    for (const FlashcardSession &session : sessions) {
        const QDateTime start = session.startedAt.toLocalTime();
        const QDateTime end = session.endedAt.toLocalTime();
        const QString range = germanUiLocale().toString(start, "dd.MM.yyyy, HH:mm") + " – "
            + germanUiLocale().toString(end, start.date() == end.date() ? "HH:mm" : "dd.MM.yyyy, HH:mm");
        const QString text = flashcardSessionTitle(session.cardCount) + '\n' + range;
        auto *item = new QListWidgetItem(Icons::get(Icons::Layers), text, sessionHistory);
        item->setToolTip(text);
    }
    sessionHistoryPanel->setVisible(!sessions.empty());
}

void LearningView::showStartScreen() {
    const bool hasDueCards = currentIndex < flashcards.size();
    const auto dueCount = hasDueCards ? flashcards.size() - currentIndex : 0;

    dueCountLabel->setText(QString::number(dueCount));
    dueCountLabel->setVisible(hasDueCards);
    dueCaptionLabel->setText(hasDueCards ? "Fällige Karten" : "Keine fälligen Karten");
    startButton->setVisible(hasDueCards);

    metadataMenu->hide();
    screens->setCurrentWidget(startScreen);
    updateSessionActions();
}

void LearningView::rateFlashcard(FlashcardRating rating) {
    if (!ratingWidget->isEnabled() || currentIndex >= flashcards.size()) {
        return;
    }
    if (flashcardElapsed.elapsed() >= inactivityTimeoutMs) {
        endSession(true);
        return;
    }

    sessionScreen->setFocus(Qt::OtherFocusReason);
    ratingPending = true;
    updateSessionActions();
    const auto ms = static_cast<int>(flashcardShownAt.msecsTo(answerOpenedAt));

    apiClient.rateFlashcard(
        flashcards[currentIndex].id,
        *sessionId,
        ReviewFlashcard{
            .rating = static_cast<std::int16_t>(rating),
            .durationMs = ms
        });
}

void LearningView::showCurrentFlashcard() {
    const bool enteringSession = screens->currentWidget() != sessionScreen;
    flashcardShownAt = QDateTime::currentDateTime();
    flashcardElapsed.start();
    sessionTimer.start();
    updateSessionCountdown();
    const FlashcardReviewQueueItem &flashcard = flashcards[currentIndex];
    front->setText(flashcard.front);
    hint->setText(flashcard.hint);
    back->setText(flashcard.back);
    hint->hide();
    back->hide();
    revealHint->setVisible(!flashcard.hint.isEmpty());
    revealAnswer->show();
    ratingWidget->hide();
    metadataMenu->hide();
    updateMetadata();
    updateCommentButton();

    const auto remaining = flashcards.size() - currentIndex;
    remainingLabel->setText(remaining == 1 ? "1 Karte verbleibend"
                                          : QString("%1 Karten verbleibend").arg(remaining));
    progress->setRange(0, static_cast<int>(flashcards.size()));
    progress->setValue(static_cast<int>(currentIndex));

    for (std::size_t i = 0; i < ratingOptions.size(); ++i) {
        const auto &option = ratingOptions[i];
        const QString interval = formatInterval(flashcard.preview.*option.interval);
        ratingControls[i].button->setText(QString("%1 (%2)\n%3").arg(option.title).arg(i + 1).arg(interval));
    }

    screens->setCurrentWidget(sessionScreen);
    updateSessionActions();
    cardScrollArea->verticalScrollBar()->setValue(0);
    if (enteringSession) {
        sessionScreen->setFocus(Qt::OtherFocusReason);
    }
}

void LearningView::showHint() {
    revealHint->hide();
    hint->show();
    updateSessionActions();
    sessionScreen->setFocus(Qt::OtherFocusReason);
}

void LearningView::showAnswer() {
    answerOpenedAt = QDateTime::currentDateTime();
    revealAnswer->hide();
    back->show();
    ratingWidget->show();
    updateSessionActions();
    sessionScreen->setFocus(Qt::OtherFocusReason);
}

void LearningView::updateSessionActions() {
    const bool active = screens->currentWidget() == sessionScreen;
    hintShortcut->setEnabled(active && !revealHint->isHidden());
    answerShortcut->setEnabled(active && !revealAnswer->isHidden());
    const bool canRate = active && !ratingPending && !ratingWidget->isHidden();
    ratingWidget->setEnabled(canRate);
    for (const auto &control : ratingControls) {
        control.shortcut->setEnabled(canRate);
    }
}

void LearningView::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        apiClient.getFlashcardSessions();
    }
}

void LearningView::hideEvent(QHideEvent* event) {
    if (!WorkspaceManager::isTransferringView(this)) {
        endSession();
    }
    QWidget::hideEvent(event);
}

void LearningView::refreshMetadata() {
    if (screens->currentWidget() == sessionScreen && currentIndex < flashcards.size()) {
        updateMetadata();
    }
}

void LearningView::updateMetadata() {
    const FlashcardReviewQueueItem &flashcard = flashcards[currentIndex];
    metadataValues[0]->setText(flashcardStateName(flashcard.reviewStateId));
    metadataValues[1]->setText(retentionLevelText(apiClient.metadata(), flashcard.retentionClassId));
    metadataValues[2]->setText(metricText(flashcard.stability));
    metadataValues[3]->setText(metricText(flashcard.difficulty));
    metadataValues[4]->setText(QString::number(flashcard.learningStep));
}

void LearningView::showCurrentComments() {
    if (currentIndex >= flashcards.size()) {
        return;
    }
    FlashcardReviewQueueItem &flashcard = flashcards[currentIndex];
    showCommentsDialog(
        learningCard,
        apiClient,
        flashcard.id,
        "Kommentare – Lernkarte",
        flashcard.comments
    );
    updateCommentButton();
}

void LearningView::updateCommentButton() {
    if (currentIndex >= flashcards.size() || flashcards[currentIndex].comments.empty()) {
        commentButton->hide();
        return;
    }
    commentButton->setText(
        QString::number(static_cast<int>(flashcards[currentIndex].comments.size()))
    );
    commentButton->show();
}
