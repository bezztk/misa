#ifndef DESKTOP_MAINWINDOW_H
#define DESKTOP_MAINWINDOW_H

#include <QMainWindow>
#include <QStringList>
#include "../api/ApiClient.h"
#include "SpeechController.h"

class QCloseEvent;
class QLabel;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QTimer;
class ChromeBar;
class WorkspaceManager;
class TaskView;
class PersonView;
class ShoppingView;
class BooksView;
class BookReader;
class ContextView;
class CalendarView;
class DecisionJournalView;
class ExperimentView;
class SelfImageView;
class DomainView;
class IdeaView;
class LanguageView;
class LearningArea;
class TextCollectionView;
class MediaView;
class GalleryView;
class DanceView;
class NutritionView;
class MusicView;
class RssView;
class SourceView;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
#endif

private:
    QWidget *createStartupPage();
    void startStartup();
    void checkStartupServer();
    void loadStartupData();
    void finishStartupRequest(const QString &name, bool loaded);
    void showToast(const QString &message);
    void positionToast();
    TaskView *openTasks();
    PersonView *openPersons();
    ShoppingView *openShopping();
    ContextView *openContexts();
    CalendarView *openCalendar();
    void openJournal();
    DecisionJournalView *openDecisionJournal();
    ExperimentView *openExperiments();
    SelfImageView *openSelfImage();
    LanguageView *openLanguages();
    IdeaView *openIdeas();
    LearningArea *openLearning();
    RssView *openRss();
    SourceView *openSources();
    BooksView *openBooks();
    BookReader *openBook(int id, const QString &title);
    TextCollectionView *openTextEntries();
    void openFiles();
    MediaView *openMedia();
    GalleryView *openGallery();
    DanceView *openDance();
    void openFitness(int workoutPlanId = 0);
    NutritionView *openNutrition();
    void openVideo(int assetId, const QString &title);
    MusicView *openMusic();
    void openDomainNotes();
    void openDomainNode(int nodeId, const QString &title, const DomainView *navigation);

    ApiClient apiClient;
    SpeechController speech;
    ChromeBar *chromeBar = nullptr;
    QStackedWidget *pages;
    QWidget *workspacePage;
    QLabel *startupConnection;
    QLabel *startupDetails;
    QLabel *startupError;
    QProgressBar *startupProgress;
    QPushButton *startupRetry;
    QStringList startupMessages;
    QStringList startupFailures;
    int startupPending = 0;
    WorkspaceManager *workspaceManager;
    QLabel *toastLabel;
    QTimer *toastTimer;
    bool startupComplete = false;
    bool closeAfterSave = false;
};

#endif //DESKTOP_MAINWINDOW_H
