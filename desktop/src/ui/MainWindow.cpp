#include "MainWindow.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "AchievementNotifications.h"
#include "CalendarView.h"
#include "BookViews.h"
#include "ChromeBar.h"
#include "ContextView.h"
#include "DialogUtils.h"
#include "DomainView.h"
#include "FlashcardListView.h"
#include "IdeaView.h"
#include "LearningView.h"
#include "MediaView.h"
#include "MusicView.h"
#include "NavigationSidebar.h"
#include "RssView.h"
#include "SettingsView.h"
#include "ShoppingView.h"
#include "ShortTermLearningView.h"
#include "SoundFeedback.h"
#include "SourceView.h"
#include "StartupView.h"
#include "TextCollectionView.h"
#include "JournalView.h"
#include "LanguageView.h"
#include "GalleryView.h"
#include "DanceView.h"
#include "FitnessView.h"
#include "NutritionView.h"
#include "TaskView.h"
#include "PersonView.h"
#include "VideoPlayer.h"
#include "WorkspaceManager.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <array>
#include <memory>

namespace {
struct StartupRequest {
    const char *name;
    void (ApiClient::*load)(ApiClient::LoadFinished);
};
constexpr std::array startupRequests{
    StartupRequest{"Aufgaben", &ApiClient::getTasks},
    StartupRequest{"Kontexte", &ApiClient::getContexts},
    StartupRequest{"Metadaten", &ApiClient::getMetadata},
    StartupRequest{"Ideen", &ApiClient::getIdeas},
    StartupRequest{"Lernkarten", &ApiClient::getDueFlashcardCount},
    StartupRequest{"RSS-Feeds", &ApiClient::getRssFeeds},
    StartupRequest{"RSS-Einträge", &ApiClient::getRssEntries},
    StartupRequest{"Routine-Ausführungen", &ApiClient::generateRoutineExecutions},
};
static_assert(startupRequests.size() + 1 == StartupView::stepCount);
}

class LearningArea final : public QWidget {
public:
    explicit LearningArea(ApiClient &apiClient) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        const int gap = Theme::metric("spaceMd");
        auto *navigation = new QHBoxLayout;
        navigation->setContentsMargins(gap, 0, gap, 0);
        tabs = new QTabBar(this);
        tabs->setStyleSheet(Theme::style(Theme::sectionTabs));
        tabs->setAccessibleName("Lernkarten");
        tabs->setDrawBase(false);
        tabs->setExpanding(false);
        tabs->addTab("Langzeitlernen");
        tabs->addTab("Kurzzeitlernen");
        tabs->addTab("Langzeitlernkarten");
        navigation->addWidget(tabs, 0, Qt::AlignLeft);
        navigation->addStretch(1);

        auto *queueToggle = new QToolButton(this);
        queueToggle->setIcon(Icons::get(Icons::Sidebar));
        queueToggle->setIconSize(Theme::iconSize("iconStandard"));
        queueToggle->setAccessibleName("Lernkarten-Warteschlange umschalten");
        queueToggle->setToolTip("Warteschlange einklappen");
        const int toggleSize = Theme::metric("chromeBarHeight");
        queueToggle->setFixedSize(toggleSize, toggleSize);
        queueToggle->setAutoRaise(true);
        queueToggle->setFocusPolicy(Qt::TabFocus);
        queueToggle->setCheckable(true);
        queueToggle->setChecked(true);
        navigation->addWidget(queueToggle, 0, Qt::AlignVCenter);
        layout->addLayout(navigation);

        auto *divider = new QWidget(this);
        divider->setFixedHeight(Theme::metric("borderWidth"));
        divider->setStyleSheet(Theme::style("background: ${borderSubtle};"));
        layout->addWidget(divider);

        auto *pages = new QStackedWidget(this);
        longTerm = new LearningView(apiClient, pages);
        shortTerm = new ShortTermLearningView(apiClient, pages);
        pages->addWidget(longTerm);
        pages->addWidget(shortTerm);
        pages->addWidget(new FlashcardListView(apiClient, pages));
        layout->addWidget(pages, 1);

        connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);
        connect(tabs, &QTabBar::currentChanged, queueToggle, [queueToggle](const int index) {
            queueToggle->setVisible(index == LongTerm);
        });
        connect(queueToggle, &QToolButton::toggled, longTerm, &LearningView::setQueueExpanded);
        connect(queueToggle, &QToolButton::toggled, queueToggle, [queueToggle](const bool expanded) {
            queueToggle->setToolTip(expanded ? "Warteschlange einklappen" : "Warteschlange ausklappen");
        });

        connect(&apiClient, &ApiClient::metadataReceived, longTerm, &LearningView::refreshMetadata);
        longTerm->refreshMetadata();
    }

    void refreshLongTerm() {
        tabs->setCurrentIndex(LongTerm);
        longTerm->reloadFlashcards();
    }

    void createLongTermFlashcard() {
        tabs->setCurrentIndex(LongTerm);
        longTerm->openCreateFlashcardDialog();
    }

    void createShortTermSet() {
        tabs->setCurrentIndex(ShortTerm);
        shortTerm->openCreateSetDialog();
    }

private:
    enum Tab { LongTerm, ShortTerm };

    QTabBar *tabs;
    LearningView *longTerm;
    ShortTermLearningView *shortTerm;
};

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), apiClient(this), speech(apiClient, *this) {
    setWindowTitle("Misa");
    resize(1600, 900);

    auto *body = new QWidget(this);
    pages = new QStackedLayout(body);
    pages->setContentsMargins(0, 0, 0, 0);
    std::array<QString, StartupView::stepCount> stepNames;
    stepNames[0] = "Serververbindung";
    for (int i = 1; i < StartupView::stepCount; ++i) {
        stepNames[i] = QString::fromUtf8(startupRequests[i - 1].name);
    }
    startupView = new StartupView(stepNames, body);
    pages->addWidget(startupView);
    workspacePage = new QWidget(body);
    pages->addWidget(workspacePage);
    setCentralWidget(body);
    connect(startupView, &StartupView::retryRequested, this, &MainWindow::startStartup);
    connect(startupView, &StartupView::workspaceTransitionStarted, this, [this] {
        pages->setStackingMode(QStackedLayout::StackAll);
        startupView->raise();
    });
    connect(startupView, &StartupView::finished, this, [this] {
        pages->setCurrentWidget(workspacePage);
        pages->setStackingMode(QStackedLayout::StackOne);
    });

    chromeBar = new ChromeBar(this);
    setMenuWidget(chromeBar);
    auto *sidebarToggle = new QToolButton(chromeBar);
    sidebarToggle->setIcon(Icons::get(Icons::Sidebar));
    sidebarToggle->setIconSize(Theme::iconSize("iconStandard"));
    sidebarToggle->setAccessibleName("Hauptnavigation umschalten");
    sidebarToggle->setToolTip("Hauptnavigation ausklappen");
    const int chromeButtonSize = Theme::metric("chromeBarHeight");
    sidebarToggle->setFixedSize(chromeButtonSize, chromeButtonSize);
    sidebarToggle->setCheckable(true);
    sidebarToggle->setChecked(true);
    sidebarToggle->setFocusPolicy(Qt::TabFocus);
    chromeBar->addControl(sidebarToggle);
    chromeBar->addSpeechControls(speech);
    sidebarToggle->hide();
    connect(pages, &QStackedLayout::currentChanged, sidebarToggle,
            [this, sidebarToggle] { sidebarToggle->setVisible(pages->currentWidget() == workspacePage); });

    auto *bodyLayout = new QHBoxLayout(workspacePage);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto *navigation = new NavigationSidebar(apiClient, workspacePage);
    workspaceManager = new WorkspaceManager(speech, workspacePage);
    connect(&apiClient, &ApiClient::bookMetadataChanged, this, [this](const int id, const QString &title) {
        workspaceManager->setViewTitle(QString("books:%1").arg(id), title);
    });
    bodyLayout->addWidget(navigation);
    bodyLayout->addWidget(workspaceManager, 1);

    connect(sidebarToggle, &QToolButton::toggled, this,
            [navigation, sidebarToggle](const bool collapsed) {
                navigation->setExpanded(!collapsed);
                sidebarToggle->setToolTip(collapsed
                    ? "Hauptnavigation ausklappen" : "Hauptnavigation einklappen");
            });
    connect(sidebarToggle, &QToolButton::clicked, this, [] {
        SoundFeedback::instance().play(SoundFeedback::Cue::Navigation);
    });

    connect(workspaceManager, &WorkspaceManager::activeViewChanged,
            navigation, &NavigationSidebar::setActiveView);
    connect(navigation, &NavigationSidebar::openTasksRequested,
            this, &MainWindow::openTasks);
    connect(navigation, &NavigationSidebar::openPersonsRequested, this, &MainWindow::openPersons);
    connect(navigation, &NavigationSidebar::openShoppingRequested, this, &MainWindow::openShopping);
    connect(navigation, &NavigationSidebar::addShoppingFoodRequested, this,
            [this] { openShopping()->addFood(); });
    connect(navigation, &NavigationSidebar::createProductCategoryRequested, this,
            [this] { openShopping()->createCategory(); });
    connect(navigation, &NavigationSidebar::createPurchaseDecisionRequested, this,
            [this] { openShopping()->createDecision(); });
    connect(navigation, &NavigationSidebar::createPersonRequested,
            this, [this] { openPersons()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::openContextsRequested,
            this, &MainWindow::openContexts);
    connect(navigation, &NavigationSidebar::openCalendarRequested,
            this, &MainWindow::openCalendar);
    connect(navigation, &NavigationSidebar::openJournalRequested, this, &MainWindow::openJournal);
    connect(navigation, &NavigationSidebar::openLanguagesRequested, this, &MainWindow::openLanguages);
    connect(navigation, &NavigationSidebar::createExpressionRequested, this,
            [this] { openLanguages()->createExpression(); });
    connect(navigation, &NavigationSidebar::createLanguageContextRequested, this,
            [this] { openLanguages()->createContext(); });
    connect(navigation, &NavigationSidebar::openIdeasRequested,
            this, &MainWindow::openIdeas);
    connect(navigation, &NavigationSidebar::openLearningRequested,
            this, &MainWindow::openLearning);
    connect(navigation, &NavigationSidebar::createFlashcardRequested,
            this, [this] { openLearning()->createLongTermFlashcard(); });
    connect(navigation, &NavigationSidebar::createLearningSetRequested,
            this, [this] { openLearning()->createShortTermSet(); });
    connect(navigation, &NavigationSidebar::openRssRequested,
            this, &MainWindow::openRss);
    connect(navigation, &NavigationSidebar::openSourcesRequested,
            this, &MainWindow::openSources);
    connect(navigation, &NavigationSidebar::createUrlSourceRequested,
            this, [this] { openSources()->openCreateUrlDialog(); });
    connect(navigation, &NavigationSidebar::createDocumentSourceRequested,
            this, [this] { openSources()->openCreateDocumentDialog(); });
    connect(navigation, &NavigationSidebar::manageSourceCategoriesRequested,
            this, [this] { openSources()->openCategoriesDialog(); });
    connect(navigation, &NavigationSidebar::openTextEntriesRequested,
            this, &MainWindow::openTextEntries);
    connect(navigation, &NavigationSidebar::openBooksRequested,
            this, &MainWindow::openBooks);
    connect(navigation, &NavigationSidebar::importBookRequested, this,
            [this](QAction &action) { openBooks()->importBook(action); });
    connect(navigation, &NavigationSidebar::createTextEntryRequested, this,
            [this] { openTextEntries()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::manageTextCategoriesRequested, this,
            [this] { openTextEntries()->openCategoriesDialog(); });
    connect(navigation, &NavigationSidebar::openMediaRequested,
            this, &MainWindow::openMedia);
    connect(navigation, &NavigationSidebar::importMediaRequested,
            this, [this] { openMedia()->openImportDialog(); });
    connect(navigation, &NavigationSidebar::openGalleryRequested, this, &MainWindow::openGallery);
    connect(navigation, &NavigationSidebar::openDanceRequested, this, &MainWindow::openDance);
    connect(navigation, &NavigationSidebar::openFitnessRequested, this, [this] { openFitness(); });
    connect(navigation, &NavigationSidebar::openNutritionRequested, this, [this] { openNutrition(); });
    connect(navigation, &NavigationSidebar::createRecipeRequested, this, [this] { openNutrition()->createRecipe(); });
    connect(navigation, &NavigationSidebar::createWorkoutPlanRequested, this, [this] {
        const auto name = showTextInputDialog(this, "Trainingsplan erstellen", "Name");
        if (name && !name->trimmed().isEmpty()) apiClient.createWorkoutPlan(name->trimmed());
    });
    connect(&apiClient, &ApiClient::workoutPlanCreated, this, &MainWindow::openFitness);
    connect(navigation, &NavigationSidebar::importGalleryMediaRequested, this, [this] { openGallery()->importMedia(); });
    connect(navigation, &NavigationSidebar::addArtworkRequested, this, [this] { openGallery()->addArtwork(); });
    connect(navigation, &NavigationSidebar::importGalleryIconRequested, this, [this] { openGallery()->importIcon(); });
    connect(navigation, &NavigationSidebar::createGalleryAlbumRequested, this, [this] { openGallery()->createAlbum(); });
    connect(navigation, &NavigationSidebar::openMusicRequested, this, &MainWindow::openMusic);
    connect(navigation, &NavigationSidebar::openSettingsRequested, this, &MainWindow::openSettings);
    connect(navigation, &NavigationSidebar::importMusicRequested,
            this, [this] { openMusic()->openImportDialog(); });
    connect(navigation, &NavigationSidebar::createMusicGenreRequested,
            this, [this] { openMusic()->openCreateGenreDialog(); });
    connect(navigation, &NavigationSidebar::createRssFeedRequested,
            this, [this] { openRss()->openCreateFeedDialog(); });
    connect(navigation, &NavigationSidebar::refreshAllRssRequested,
            this, [this] { apiClient.refreshAllRssFeeds(); });
    connect(navigation, &NavigationSidebar::createTaskRequested,
            this, [this] { openTasks()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::createContextRequested,
            this, [this] { openContexts()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::createCalendarEntryRequested,
            this, [this] { openCalendar()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::refreshCalendarRequested,
            this, [this] { openCalendar()->refresh(); });
    connect(navigation, &NavigationSidebar::createIdeaRequested,
            this, [this] { openIdeas()->openCreateDialog(); });
    connect(navigation, &NavigationSidebar::refreshLearningRequested,
            this, [this] { openLearning()->refreshLongTerm(); });
    connect(navigation, &NavigationSidebar::openDomainNotesRequested,
            this, &MainWindow::openDomainNotes);

    toastLabel = new QLabel(this);
    toastLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    toastLabel->setAlignment(Qt::AlignCenter);
    toastLabel->setStyleSheet(Theme::style(Theme::toast));
    toastLabel->hide();
    toastTimer = new QTimer(this);
    toastTimer->setSingleShot(true);
    connect(toastTimer, &QTimer::timeout, toastLabel, &QLabel::hide);

    auto *achievements = new AchievementNotifications(*this);
    connect(&apiClient, &ApiClient::taskCompleted, achievements, [achievements](const QString &name) {
        achievements->enqueue(Icons::get(Icons::Check, Theme::color("success")), "Aufgabe abgeschlossen", name);
    });

    connect(&apiClient, &ApiClient::taskOpenRequested, this,
            [this](const int id) { openTasks()->showTask(id); }, Qt::QueuedConnection);
    connect(&apiClient, &ApiClient::calendarEntryOpenRequested, this,
            [this](const int id) { openCalendar()->showEntry(id); }, Qt::QueuedConnection);
    connect(&apiClient, &ApiClient::ideaOpenRequested, this,
            [this](const int id) { openIdeas()->showIdea(id); }, Qt::QueuedConnection);
    connect(&apiClient, &ApiClient::personOpenRequested, this,
            [this](const int id) { openPersons()->showPerson(id); }, Qt::QueuedConnection);
    connect(&apiClient, &ApiClient::contextOpenRequested, this,
            [this](const int id) { openContexts()->showContext(id); }, Qt::QueuedConnection);
    connect(&apiClient, &ApiClient::domainNodeOpenRequested, this,
            [this](const int id, const QString &title) { openDomainNode(id, title, nullptr); },
            Qt::QueuedConnection);
    const auto refreshSharedTasks = [this] { apiClient.getTasks(); };
    connect(&apiClient, &ApiClient::taskCreated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::taskUpdated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::taskDeleted, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::personsChanged, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::calendarEntryCreated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::calendarEntryUpdated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::calendarEntryDeleted, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::routineCreated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::routinesChanged, this, refreshSharedTasks);
    const auto refreshCalendarEntries = [this] { apiClient.getCalendarEntries(); };
    connect(&apiClient, &ApiClient::calendarEntryCreated, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::calendarEntryUpdated, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::calendarEntryDeleted, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::taskDeleted, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::taskUpdated, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::routineCreated, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::routinesChanged, this, refreshCalendarEntries);
    connect(&apiClient, &ApiClient::routineFeatureRequested, this, [this](const QString &key, const int workoutPlanId) {
        if (key == "rss") openRss();
        else if (key == "ideas") openIdeas();
        else if (key == "learning") openLearning();
        else if (key == "media") openMedia();
        else if (key == "gallery") openGallery();
        else if (key == "dance") openDance();
        else if (key == "fitness" || key == "workout") openFitness(workoutPlanId);
    });
    auto *routineClock = new QTimer(this);
    connect(routineClock, &QTimer::timeout, this, [this] {
        if (startupComplete) {
            apiClient.generateRoutineExecutions();
        }
    });
    routineClock->start(60'000);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::domainNodeContextUpdated, this, refreshSharedTasks);
    connect(&apiClient, &ApiClient::contextsChanged, this, [this] {
        apiClient.getContexts();
        apiClient.getTasks();
        apiClient.getIdeas();
    });
    connect(&apiClient, &ApiClient::goalsChanged, this, [this] { apiClient.getContexts(); });
    const auto refreshIdeas = [this] { apiClient.getIdeas(); };
    connect(&apiClient, &ApiClient::ideaCreated, this, refreshIdeas);
    connect(&apiClient, &ApiClient::ideaUpdated, this, refreshIdeas);
    connect(&apiClient, &ApiClient::ideaDeleted, this, refreshIdeas);
    const auto refreshRss = [this] {
        apiClient.getRssFeeds();
        apiClient.getRssEntries();
    };
    connect(&apiClient, &ApiClient::rssFeedCreated, this, refreshRss);
    connect(&apiClient, &ApiClient::rssFeedUpdated, this, refreshRss);
    connect(&apiClient, &ApiClient::rssFeedDeleted, this, refreshRss);
    connect(&apiClient, &ApiClient::rssFeedsRefreshed, this, refreshRss);
    connect(&apiClient, &ApiClient::rssFeedEntriesRead, this, refreshRss);
    connect(&apiClient, &ApiClient::rssEntryUpdated, this, [this] { apiClient.getRssEntries(); });
    connect(&apiClient, &ApiClient::flashcardsChanged, this,
            [this] { apiClient.getDueFlashcards(); });
    connect(&apiClient, &ApiClient::flashcardRated, this,
            [this] { apiClient.getDueFlashcardCount(); });
    connect(&apiClient, &ApiClient::requestFailed, this,
            [this](const QString &message) {
                QMessageBox::warning(this, "Netzwerkfehler", message);
            });

    connect(&apiClient, &ApiClient::domainNodeDeleted, this,
            [this](const int nodeId) {
                workspaceManager->closeView(
                    "domain_node:" + QString::number(nodeId)
                );
            });
    connect(&apiClient, &ApiClient::domainNodeFieldUpdated, this,
            [this](const int nodeId, const DomainNodeField field,
                   const QJsonValue &value) {
                if (field == DomainNodeField::Name) {
                    apiClient.getTasks();
                    workspaceManager->setViewTitle(
                        "domain_node:" + QString::number(nodeId),
                        value.toString()
                    );
                }
            });

    connect(&apiClient, &ApiClient::taskCreated, this,
            [this] { showToast("Aufgabe erstellt"); });
    connect(&apiClient, &ApiClient::taskUpdated, this,
            [this] { showToast("Aufgabe aktualisiert"); });
    connect(&apiClient, &ApiClient::calendarEntryCreated, this,
            [this] { showToast("Kalendereintrag erstellt"); });
    connect(&apiClient, &ApiClient::calendarEntryUpdated, this,
            [this] { showToast("Kalendereintrag aktualisiert"); });
    connect(&apiClient, &ApiClient::ideaCreated, this,
            [this] { showToast("Idee erstellt"); });
    connect(&apiClient, &ApiClient::ideaUpdated, this,
            [this] { showToast("Idee aktualisiert"); });
    connect(&apiClient, &ApiClient::mediaImported, this,
            [this] { showToast("Medium importiert"); });
    connect(&apiClient, &ApiClient::flashcardCreated, this,
            [this] { showToast("Lernkarte erstellt"); });
    connect(&apiClient, &ApiClient::flashcardUpdated, this,
            [this] { showToast("Lernkarte aktualisiert"); });
    connect(&apiClient, &ApiClient::pursuitUpdated, this,
            [this] { showToast("Bestrebung aktualisiert"); });
    connect(&apiClient, &ApiClient::domainNodeCreated, this,
            [this](const DomainNode &) { showToast("Knowledge Node erstellt"); });
    connect(&apiClient, &ApiClient::domainNodeFieldUpdated, this,
            [this](const int, const DomainNodeField, const QJsonValue &) {
                showToast("Knowledge Node aktualisiert");
            });
    connect(&apiClient, &ApiClient::documentCreated, this,
            [this](const Document &) { showToast("Aufschrieb erstellt"); });

    openTasks();
    QTimer::singleShot(0, this, [this] {
        startupView->start();
        startStartup();
    });
}

void MainWindow::startStartup() {
    startupFailed = false;
    startupView->resetSteps();
    startupView->setStepState(0, StartupView::StepState::Loading);
    checkStartupServer();
}

void MainWindow::checkStartupServer() {
    apiClient.checkServer([this](const bool reachable) {
        if (!reachable) {
            startupView->setStepState(0, StartupView::StepState::WaitingForServer);
            QTimer::singleShot(1000, this, &MainWindow::checkStartupServer);
            return;
        }

        startupView->setStepState(0, StartupView::StepState::Complete);
        loadStartupData();
    });
}

void MainWindow::loadStartupData() {
    if (!startupQuoteRequested) {
        startupQuoteRequested = true;
        apiClient.getTextEntries([this](const std::vector<TextEntry> &entries) {
            std::vector<const TextEntry *> quotes;
            for (const auto &entry : entries) {
                if (entry.kind == TextEntryKind::Quote && !entry.content.trimmed().isEmpty()) {
                    quotes.push_back(&entry);
                }
            }
            if (!quotes.empty()) {
                const auto &entry = *quotes[QRandomGenerator::global()->bounded(static_cast<int>(quotes.size()))];
                startupView->setQuote(entry.content.trimmed(), entry.author.trimmed());
            }
        });
    }

    startupPending = static_cast<int>(startupRequests.size());
    for (int step = 1; step < StartupView::stepCount; ++step) {
        startupView->setStepState(step, StartupView::StepState::Loading);
        (apiClient.*startupRequests[step - 1].load)([this, step](const bool loaded) {
            finishStartupRequest(step, loaded);
        });
    }
}

void MainWindow::finishStartupRequest(const int step, const bool loaded) {
    startupView->setStepState(step, loaded ? StartupView::StepState::Complete : StartupView::StepState::Failed);
    startupFailed = startupFailed || !loaded;
    if (--startupPending != 0) return;
    if (startupFailed) {
        startupView->showRetry();
        return;
    }

    startupComplete = true;
    startupView->setReady();
    apiClient.getCalendarEntries();
    apiClient.refreshAllRssFeeds([this](const bool refreshed) {
        if (refreshed) {
            apiClient.getRssFeeds([](bool) {});
            apiClient.getRssEntries([](bool) {});
        }
    });
}

TaskView *MainWindow::openTasks() {
    bool created = false;
    auto *view = static_cast<TaskView *>(workspaceManager->openView(
        "tasks", "Aufgaben", Icons::get(Icons::Checklist), [this, &created] {
            created = true;
            return new TaskView(apiClient);
        }
    ));
    if (created && startupComplete) {
        apiClient.getContexts();
        apiClient.getTasks();
        apiClient.getCalendarEntries();
        apiClient.getRoutines();
    }
    return view;
}

PersonView *MainWindow::openPersons() {
    return static_cast<PersonView *>(workspaceManager->openView(
        "persons", "Personen", Icons::get(Icons::Persons), [this] { return new PersonView(apiClient); }
    ));
}

ShoppingView *MainWindow::openShopping() {
    return static_cast<ShoppingView *>(workspaceManager->openView(
        "shopping", "Einkauf", Icons::get(Icons::ShoppingCart), [this] {
            auto *view = new ShoppingView(apiClient);
            connect(view, &ShoppingView::toastRequested, this, &MainWindow::showToast);
            return view;
        }
    ));
}

ContextView *MainWindow::openContexts() {
    return static_cast<ContextView *>(workspaceManager->openView(
        "contexts", "Kontexte", Icons::get(Icons::Category),
        [this] { return new ContextView(apiClient); }
    ));
}

CalendarView *MainWindow::openCalendar() {
    return static_cast<CalendarView *>(workspaceManager->openView(
        "calendar", "Kalender", Icons::get(Icons::Calendar), [this] {
            auto *view = new CalendarView(apiClient);
            connect(view, &CalendarView::openDomainNodeRequested, this,
                    [this](const int nodeId, const QString &title) {
                        openDomainNode(nodeId, title, nullptr);
                    });
            return view;
        }
    ));
}

void MainWindow::openJournal() {
    workspaceManager->openView(
        "journal", "Tagebuch", Icons::get(Icons::Journal), [this] { return new JournalView(apiClient); }
    );
}

LanguageView *MainWindow::openLanguages() {
    return static_cast<LanguageView *>(workspaceManager->openView(
        "languages", "Sprachen", Icons::get(Icons::Language), [this] { return new LanguageView(apiClient); }
    ));
}

IdeaView *MainWindow::openIdeas() {
    bool created = false;
    auto *view = static_cast<IdeaView *>(workspaceManager->openView(
        "ideas", "Gedanken", Icons::get(Icons::Thoughts), [this, &created] {
            created = true;
            auto *view = new IdeaView(apiClient);
            connect(&apiClient, &ApiClient::metadataReceived,
                    view, &IdeaView::refreshMetadata);
            view->refreshMetadata();
            return view;
        }
    ));
    if (created) {
        apiClient.getIdeas();
    }
    return view;
}

LearningArea *MainWindow::openLearning() {
    return static_cast<LearningArea *>(workspaceManager->openView(
        "learning", "Lernkarten", Icons::get(Icons::Layers),
        [this] { return new LearningArea(apiClient); }
    ));
}

RssView *MainWindow::openRss() {
    bool created = false;
    auto *view = static_cast<RssView *>(workspaceManager->openView(
        "rss", "RSS", Icons::get(Icons::Rss), [this, &created] {
            created = true;
            return new RssView(apiClient);
        }
    ));
    if (created) {
        view->refresh();
    }
    return view;
}

SourceView *MainWindow::openSources() {
    return static_cast<SourceView *>(workspaceManager->openView(
        "sources", "Quellen", Icons::get(Icons::Bookmark),
        [this] { return new SourceView(apiClient); }
    ));
}

TextCollectionView *MainWindow::openTextEntries() {
    return static_cast<TextCollectionView *>(workspaceManager->openView(
        "text-entries", "Textsammlung", Icons::get(Icons::Quotes), [this] {
            auto *view = new TextCollectionView(apiClient);
            connect(view, &TextCollectionView::bookTextEntryRequested, this, [this](const TextEntry &entry) {
                openBook(*entry.bookId, entry.bookTitle)->openTextEntry(entry);
            });
            return view;
        }
    ));
}

BooksView *MainWindow::openBooks() {
    return static_cast<BooksView *>(workspaceManager->openView(
        "books", "Bücher", Icons::get(Icons::Book), [this] {
            auto *view = new BooksView(apiClient, *workspaceManager);
            connect(view, &BooksView::bookRequested, this, [this](const int id, const QString &title) {
                openBook(id, title);
            });
            return view;
        }
    ));
}

BookReader *MainWindow::openBook(const int id, const QString &title) {
    auto reader = std::make_shared<QPointer<BookReader>>();
    return static_cast<BookReader *>(workspaceManager->openView(
        QString("books:%1").arg(id), title, Icons::get(Icons::Book),
        [this, id, reader] {
            *reader = new BookReader(apiClient, id);
            return reader->data();
        },
        [reader](std::function<void()> continuation) {
            if (*reader) {
                (*reader)->saveBeforeClose(std::move(continuation));
            } else {
                continuation();
            }
        }
    ));
}

MediaView *MainWindow::openMedia() {
    auto *view = static_cast<MediaView *>(workspaceManager->openView(
        "media", "Filmwerke", Icons::get(Icons::Media), [this] {
            return new MediaView(apiClient);
        }
    ));
    view->showOverview();
    view->refresh();
    return view;
}

GalleryView *MainWindow::openGallery() {
    return static_cast<GalleryView *>(workspaceManager->openView(
        "gallery", "Galerie", Icons::get(Icons::Gallery),
        [this] {
            auto *gallery = new GalleryView(apiClient);
            connect(gallery, &GalleryView::videoRequested, this, &MainWindow::openVideo);
            return gallery;
        }
    ));
}

DanceView *MainWindow::openDance() {
    return static_cast<DanceView *>(workspaceManager->openView(
        "dance", "Tanz", Icons::get(Icons::Dance),
        [this] {
            auto *dance = new DanceView(apiClient);
            connect(dance, &DanceView::videoRequested, this, &MainWindow::openVideo);
            return dance;
        }
    ));
}

void MainWindow::openFitness(const int workoutPlanId) {
    auto *view = static_cast<FitnessView *>(workspaceManager->openView(
        "fitness", "Fitness", Icons::get(Icons::Fitness),
        [this] {
            auto *fitness = new FitnessView(apiClient);
            connect(fitness, &FitnessView::videoRequested, this, &MainWindow::openVideo);
            return fitness;
        }
    ));
    if (workoutPlanId != 0) view->openWorkoutPlan(workoutPlanId);
}

NutritionView *MainWindow::openNutrition() {
    return static_cast<NutritionView *>(workspaceManager->openView(
        "nutrition", "Ernährung", Icons::get(Icons::Sprout),
        [this] { return new NutritionView(apiClient); }
    ));
}

void MainWindow::openVideo(int assetId, const QString &title) {
    workspaceManager->openView(
        QStringLiteral("video:%1").arg(assetId), title, Icons::get(Icons::Media),
        [assetId, title] {
            auto *video = new VideoPlayer;
            video->setSource(ApiClient::mediaAssetUrl(assetId), title);
            return video;
        }
    );
}

MusicView *MainWindow::openMusic() {
    auto music = std::make_shared<QPointer<MusicView>>();
    auto *view = static_cast<MusicView *>(workspaceManager->openView(
        "music", "Musik", Icons::get(Icons::Music),
        [this, music] {
            *music = new MusicView(apiClient);
            return music->data();
        },
        [music](std::function<void()> continuation) {
            if (*music) {
                (*music)->prepareToClose();
            }
            continuation();
        }
    ));
    view->refresh();
    return view;
}

void MainWindow::openSettings() {
    workspaceManager->openView("settings", "Einstellungen", Icons::get(Icons::Options),
        [this] { return new SettingsView(apiClient); });
}

void MainWindow::openDomainNotes() {
    workspaceManager->openView(
        "domain-notes", "Aufschriebe", Icons::get(Icons::QuillPen), [this] {
            auto *navigation = new DomainView(apiClient);
            navigation->setNodeOpenHandler(
                [this, navigation](const int nodeId, const QString &title) {
                    openDomainNode(nodeId, title, navigation);
                }
            );
            navigation->setBeforeNodeActionHandler(
                [this](const int nodeId, std::function<void()> continuation) {
                    workspaceManager->prepareView(
                        "domain_node:" + QString::number(nodeId),
                        std::move(continuation)
                    );
                }
            );
            apiClient.getDomainTree();
            return navigation;
        }
    );
}

void MainWindow::openDomainNode(
    const int nodeId, const QString &title, const DomainView *navigation
) {
    const QString key = "domain_node:" + QString::number(nodeId);
    auto view = std::make_shared<QPointer<DomainView>>();
    workspaceManager->openView(
        key,
        title,
        Icons::get(Icons::QuillPen),
        [this, nodeId, navigation, view] {
            *view = new DomainView(apiClient);
            (*view)->showNode(nodeId, navigation);
            return view->data();
        },
        [view](std::function<void()> continuation) {
            if (*view) {
                (*view)->saveBeforeClose(std::move(continuation));
            } else {
                continuation();
            }
        }
    );
}

void MainWindow::showToast(const QString &message) {
    toastLabel->setText(message);
    toastLabel->adjustSize();
    positionToast();
    toastLabel->raise();
    toastLabel->show();
    toastTimer->start(2500);
}

void MainWindow::positionToast() {
    toastLabel->move((width() - toastLabel->width()) / 2, chromeBar->height() + 24);
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    positionToast();
}

#ifdef Q_OS_WIN
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
    if (chromeBar && eventType == "windows_generic_MSG" && chromeBar->handleNativeEvent(message, result)) {
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif

void MainWindow::closeEvent(QCloseEvent *event) {
    if (closeAfterSave) {
        event->accept();
        return;
    }

    event->ignore();
    workspaceManager->prepareToClose([this] {
        setEnabled(false);
        apiClient.flushPlaybackEvents([this] {
            closeAfterSave = true;
            // Let Qt finish processing the original close event before closing again.
            QTimer::singleShot(0, this, &QWidget::close);
        });
    });
}
