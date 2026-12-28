#include "LearningView.h"
#include "resources/Icons.h"
#include "LearningUi.h"

#include "CommentUi.h"
#include "ContentEditor.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "UiLocale.h"
#include "WorkspaceManager.h"

#include <algorithm>

#include <QAbstractTextDocumentLayout>
#include <QBrush>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStringList>
#include <QTextDocument>
#include <QVariant>
#include <QVBoxLayout>
#include <QtMath>

namespace {

constexpr int actionHeight = 56;
constexpr int ratingWidth = 170;
constexpr int queuePanelWidth = 320;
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

class FlashcardDialog final : public QDialog {
public:
    FlashcardDialog(QWidget *parent, ApiClient &apiClient, const Flashcard *flashcard = nullptr)
        : QDialog(parent) {
        setWindowTitle(flashcard ? "Lernkarte bearbeiten" : "Lernkarte erstellen");
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        if (flashcard) {
            retention = new QComboBox(this);
            retention->setMinimumHeight(Theme::metric("formFieldHeight"));
            const auto loadRetentionClasses = [this, &apiClient, initialId = flashcard->retentionClassId] {
                const int selectedId = selectedRetentionClass().value_or(initialId);
                retention->clear();
                addFlashcardRetentionOptions(*retention, apiClient.metadata());
                retention->setCurrentIndex(retention->findData(selectedId));
            };
            loadRetentionClasses();
            connect(&apiClient, &ApiClient::metadataReceived, this, loadRetentionClasses);
            form->addRow("Erinnerungswahrscheinlichkeit", retention);
            addDocumentSelector(*form, apiClient, flashcard->domainNodeId);
        }

        front = new ContentEditor(apiClient, flashcard ? flashcard->front : QString{}, this);
        back = new ContentEditor(apiClient, flashcard ? flashcard->back : QString{}, this);
        for (auto *editor : {front, back}) {
            editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            editor->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        }
        back->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        form->addRow("Front", front);
        layout->addLayout(form);

        auto *backLabel = new QLabel("Back", this);
        backLabel->setProperty("formLabel", true);
        backLabel->setBuddy(back);
        layout->addWidget(backLabel);
        layout->addWidget(back, 1);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, this);
        buttons->button(QDialogButtonBox::Ok)->setText(flashcard ? "Fertig" : "Erstellen");
        if (!flashcard) {
            buttons->addButton(QDialogButtonBox::Cancel)->setText("Abbrechen");
            connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        }
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        prepareFormDialog(*this, *buttons);
        layout->setSpacing(Theme::metric("spaceSm"));

        front->ensurePolished();
        const auto resizeFront = [this](const QSizeF &size) {
            // QPlainTextEdit reports the document height in visual lines.
            const int lines = std::clamp(static_cast<int>(size.height()), 1, 4);
            const auto metrics = front->fontMetrics();
            const int padding = Theme::metric("spaceSm") + Theme::metric("borderWidth");
            const int documentMargins = qCeil(2 * front->document()->documentMargin());
            front->setFixedHeight(metrics.height() + (lines - 1) * metrics.lineSpacing()
                + 2 * padding + documentMargins);
        };
        auto *documentLayout = front->document()->documentLayout();
        connect(documentLayout, &QAbstractTextDocumentLayout::documentSizeChanged, this, resizeFront);
        resizeFront(documentLayout->documentSize());
    }

    int run() {
        QSettings settings("Misa", "misa");
        const auto key = QStringLiteral("learning/flashcardDialogSize");
        resize(settings.value(key, QSize(1000, 800)).toSize().expandedTo(minimumSizeHint()));
        const int result = execDialog(*this, retention != nullptr);
        settings.setValue(key, size());
        return result;
    }

    QString frontText() const { return front->toPlainText().trimmed(); }
    QString backText() const { return back->toPlainText().trimmed(); }
    std::optional<int> selectedRetentionClass() const {
        if (!retention || retention->currentIndex() < 0) return std::nullopt;
        return retention->currentData().toInt();
    }
    std::optional<int> selectedDocumentNodeId() const { return documentNodeId; }

private:
    struct DocumentChoice {
        int nodeId;
        QString name;
        QString label;
    };

    void addDocumentSelector(QFormLayout &form, ApiClient &apiClient, const std::optional<int> initialNodeId) {
        documentNodeId = initialNodeId;
        auto *fields = new QHBoxLayout;
        fields->setSpacing(Theme::metric("spaceSm"));
        auto *search = addSearchField(*fields, "Aufschriebe durchsuchen");
        auto *choices = new QComboBox(this);
        choices->setMinimumHeight(Theme::metric("formFieldHeight"));
        choices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        choices->setMinimumContentsLength(16);
        choices->setAccessibleName("Aufschrieb auswählen");
        choices->setPlaceholderText("Aufschrieb auswählen");
        search->setEnabled(false);
        choices->setEnabled(false);
        fields->addWidget(choices, 1);
        form.addRow("Aufschrieb", fields);

        const auto filterDocuments = [this, search, choices] {
            const QString query = search->text().trimmed();
            choices->clear();
            QString selectedName = "Kein Aufschrieb";
            int selectedIndex = -1;
            if (query.isEmpty()) {
                choices->addItem(selectedName);
                if (!documentNodeId) selectedIndex = 0;
            }
            for (const auto &document : documents) {
                const bool selected = document.nodeId == documentNodeId;
                if (selected) selectedName = document.label;
                if (!document.name.contains(query, Qt::CaseInsensitive)) continue;
                if (selected) selectedIndex = choices->count();
                choices->addItem(document.label, document.nodeId);
            }
            choices->setPlaceholderText(selectedName);
            choices->setCurrentIndex(selectedIndex);
        };
        connect(search, &QLineEdit::textChanged, this, filterDocuments);
        connect(choices, &QComboBox::activated, this, [this, choices](const int index) {
            const QVariant id = choices->itemData(index);
            documentNodeId = id.isValid() ? std::optional(id.toInt()) : std::nullopt;
        });
        apiClient.getDomainTree(*this, [this, search, choices, filterDocuments](
            const std::vector<MetadataItem> &domains, const std::vector<DomainNode> &nodes
        ) {
            QHash<int, const DomainNode *> nodesById;
            QHash<QString, int> nameCounts;
            for (const DomainNode &node : nodes) {
                nodesById.insert(node.id, &node);
                if (node.hasDocument) ++nameCounts[node.name];
            }
            for (const DomainNode &node : nodes) {
                if (!node.hasDocument) continue;
                QString label = node.name;
                if (nameCounts.value(node.name) > 1) {
                    QStringList path;
                    for (auto parentId = node.parentId; parentId;) {
                        const auto *parent = nodesById.value(*parentId);
                        if (!parent) break;
                        path.prepend(parent->name);
                        parentId = parent->parentId;
                    }
                    const auto domain = std::ranges::find(domains, node.domainId.value_or(-1), &MetadataItem::id);
                    path.prepend(domain != domains.end() ? domain->name : QStringLiteral("Ohne Bereich"));
                    label = QStringLiteral("%1 (%2)").arg(node.name, path.join(QStringLiteral(" / ")));
                }
                documents.push_back({node.id, node.name, label});
            }
            std::ranges::sort(documents, [](const QString &left, const QString &right) {
                return QString::localeAwareCompare(left, right) < 0;
            }, &DocumentChoice::label);
            filterDocuments();
            search->setEnabled(true);
            choices->setEnabled(true);
        });
    }

    QComboBox *retention = nullptr;
    std::optional<int> documentNodeId;
    std::vector<DocumentChoice> documents;
    ContentEditor *front;
    ContentEditor *back;
};

} // namespace

QString formatFlashcardRetention(const FlashcardRetentionClass &level) {
    return QString("%1 – %2 %")
        .arg(level.displayName.value_or(level.name),
             germanUiLocale().toString(level.desiredRetention * 100, 'g', 4));
}

void addFlashcardRetentionOptions(QComboBox &combo, const Metadata &metadata) {
    auto levels = metadata.flashcardRetentionClasses;
    std::ranges::sort(levels, {}, &FlashcardRetentionClass::desiredRetention);
    for (const auto &level : levels) {
        combo.addItem(formatFlashcardRetention(level), level.id);
    }
}

void showFlashcardCreateDialog(QWidget *parent, ApiClient &apiClient, const std::optional<int> nodeId) {
    FlashcardDialog dialog(parent, apiClient);
    if (dialog.run() != QDialog::Accepted) return;

    const QString front = dialog.frontText();
    const QString back = dialog.backText();
    if (!front.isEmpty() && !back.isEmpty()) {
        apiClient.createFlashcard(nodeId, front, back);
    }
}

void showFlashcardEditDialog(QWidget *parent, ApiClient &apiClient, const Flashcard &flashcard) {
    FlashcardDialog dialog(parent, apiClient, &flashcard);
    const int result = dialog.run();
    const auto nodeId = flashcard.domainNodeId;
    const auto selectedNodeId = result == QDialog::Accepted ? dialog.selectedDocumentNodeId() : nodeId;

    const auto retentionClassId = dialog.selectedRetentionClass();
    if (retentionClassId && *retentionClassId != flashcard.retentionClassId) {
        apiClient.updateFlashcardField(
            nodeId, flashcard.id, FlashcardField::RetentionClass, *retentionClassId, selectedNodeId);
    }

    const QString front = dialog.frontText();
    if (!front.isEmpty() && front != flashcard.front) {
        apiClient.updateFlashcardField(nodeId, flashcard.id, FlashcardField::Front, front, selectedNodeId);
    }

    const QString back = dialog.backText();
    if (!back.isEmpty() && back != flashcard.back) {
        apiClient.updateFlashcardField(nodeId, flashcard.id, FlashcardField::Back, back, selectedNodeId);
    }

    if (selectedNodeId != nodeId) {
        const auto value = selectedNodeId ? QJsonValue(*selectedNodeId) : QJsonValue(QJsonValue::Null);
        apiClient.updateFlashcardField(nodeId, flashcard.id, FlashcardField::DomainNode, value, selectedNodeId);
    }
}

LearningView::LearningView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    setStyleSheet(Theme::style(Theme::learningSession));

    auto *outerLayout = new QHBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);
    outerLayout->addWidget(createQueuePanel());
    screens = new QStackedWidget(this);
    outerLayout->addWidget(screens, 1);

    startScreen = createStartScreen();
    sessionScreen = createSessionScreen();
    screens->addWidget(startScreen);
    screens->addWidget(sessionScreen);

    sessionTimer.setInterval(1000);
    connect(&sessionTimer, &QTimer::timeout, this, &LearningView::updateSessionCountdown);
    connect(&apiClient, &ApiClient::flashcardsReceived, this,
            [this](const std::vector<FlashcardReviewQueueItem> &receivedFlashcards) {
                if (sessionId) {
                    return;
                }
                flashcards = receivedFlashcards;
                currentIndex = 0;
                queueList->clear();
                for (const auto &flashcard : flashcards) {
                    queueList->addItem(flashcard.front.simplified());
                }
                showStartScreen();
            });
    connect(&apiClient, &ApiClient::flashcardRated, this, [this] {
        if (!ratingPending) return;
        ratingPending = false;
        ++currentIndex;
        delete queueList->takeItem(0);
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

QWidget *LearningView::createQueuePanel() {
    auto *panel = new QFrame(this);
    panel->setObjectName("learningQueuePanel");
    panel->setFixedWidth(queuePanelWidth);
    auto *layout = new QVBoxLayout(panel);
    const int padding = Theme::metric("spaceMd");
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(Theme::metric("spaceSm"));

    metadataPanel = new QWidget(panel);
    auto *metadataLayout = new QGridLayout(metadataPanel);
    metadataLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceSm"));
    metadataLayout->setHorizontalSpacing(padding);
    metadataLayout->setVerticalSpacing(Theme::metric("spaceXs"));
    metadataLayout->setColumnStretch(1, 1);
    auto *metadataHeading = new QLabel("Aktuelle Karte", metadataPanel);
    metadataHeading->setProperty("learningPanelHeading", true);
    metadataLayout->addWidget(metadataHeading, 0, 0, 1, 2);
    for (std::size_t i = 0; i < metadataCaptions.size(); ++i) {
        auto *caption = new QLabel(metadataCaptions[i], metadataPanel);
        caption->setObjectName("learningMutedText");
        metadataValues[i] = new QLabel(metadataPanel);
        metadataValues[i]->setTextFormat(Qt::PlainText);
        metadataValues[i]->setWordWrap(true);
        metadataValues[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        const int row = static_cast<int>(i) + 1;
        metadataLayout->addWidget(caption, row, 0);
        metadataLayout->addWidget(metadataValues[i], row, 1);
    }
    metadataPanel->hide();
    layout->addWidget(metadataPanel);

    auto *queueHeading = new QLabel("Warteschlange", panel);
    queueHeading->setProperty("learningPanelHeading", true);
    layout->addWidget(queueHeading);
    remainingLabel = new QLabel(panel);
    remainingLabel->setObjectName("learningMutedText");
    layout->addWidget(remainingLabel);

    queueList = new QListWidget(panel);
    queueList->setObjectName("learningQueue");
    queueList->setAccessibleName("Warteschlange der Lernkarten");
    queueList->setFrameShape(QFrame::NoFrame);
    queueList->setFocusPolicy(Qt::NoFocus);
    queueList->setSelectionMode(QAbstractItemView::NoSelection);
    queueList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    queueList->setTextElideMode(Qt::ElideRight);
    queueList->setWordWrap(false);
    queueList->setUniformItemSizes(true);
    queueList->setResizeMode(QListView::Adjust);
    queueList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    queueList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(queueList, 1);
    return panel;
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
    cardLayout->setContentsMargins(Theme::metric("spaceMd"), Theme::metric("spaceMd"),
        Theme::metric("spaceMd"), Theme::metric("spaceSm"));
    cardLayout->setSpacing(Theme::metric("spaceLg"));

    front = new QLabel(learningCard);
    front->setObjectName("learningQuestion");
    front->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    hint = new QLabel(learningCard);
    hint->setObjectName("learningHint");
    hint->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    hint->setTextFormat(Qt::PlainText);
    back = new QLabel(learningCard);
    back->setObjectName("learningAnswer");
    back->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    for (auto *label : {front, hint, back}) {
        label->setWordWrap(true);
    }

    revealHint = new QPushButton("Hinweis anzeigen (I)", learningCard);
    revealAnswer = new QPushButton("Antwort anzeigen (Leertaste)", learningCard);
    for (auto *button : {revealHint, revealAnswer}) {
        button->setProperty("learningAction", true);
        button->setMinimumSize(184, 48);
    }
    cardLayout->addWidget(front);
    cardLayout->addWidget(hint);
    cardLayout->addWidget(revealHint, 0, Qt::AlignHCenter);
    cardLayout->addWidget(back);
    cardLayout->addWidget(revealAnswer, 0, Qt::AlignHCenter);
    cardLayout->addStretch(1);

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

void LearningView::showStartScreen() {
    const bool hasDueCards = currentIndex < flashcards.size();
    const auto dueCount = hasDueCards ? flashcards.size() - currentIndex : 0;

    dueCountLabel->setText(QString::number(dueCount));
    dueCountLabel->setVisible(hasDueCards);
    dueCaptionLabel->setText(hasDueCards ? "Fällige Karten" : "Keine fälligen Karten");
    startButton->setVisible(hasDueCards);

    screens->setCurrentWidget(startScreen);
    updateQueuePanel(false);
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
    updateQueuePanel(true);
    updateCommentButton();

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

void LearningView::updateQueuePanel(const bool hasCurrentCard) {
    const int remaining = queueList->count();
    remainingLabel->setText(remaining == 1 ? "1 Karte verbleibend"
                                          : QString("%1 Karten verbleibend").arg(remaining));
    if (hasCurrentCard) updateMetadata();
    metadataPanel->setVisible(hasCurrentCard);
    if (auto *firstCard = queueList->item(0)) {
        QFont font = queueList->font();
        font.setBold(hasCurrentCard);
        firstCard->setFont(font);
        firstCard->setBackground(hasCurrentCard ? QBrush(Theme::color("stateSelected")) : QBrush{});
        firstCard->setData(Qt::AccessibleDescriptionRole, hasCurrentCard ? QStringLiteral("Aktuelle Karte") : QString{});
    }
    queueList->scrollToTop();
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
