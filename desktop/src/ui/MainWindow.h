#ifndef DESKTOP_MAINWINDOW_H
#define DESKTOP_MAINWINDOW_H

#include <QMainWindow>
#include "../api/ApiClient.h"
#include "SpeechController.h"

class QAction;
class QCloseEvent;
class QLabel;
class QResizeEvent;
class QStackedLayout;
class QTimer;
class ChromeBar;
class StartupView;
class WorkspaceManager;
class TaskView;
class PersonView;
class ShoppingView;
class BooksView;
class BookReader;
class ContextView;
class CalendarView;
class DomainView;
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
    void startStartup();
    void checkStartupServer();
    void loadStartupData();
    void finishStartupRequest(int step, bool loaded);
    void showToast(const QString &message);
    void positionToast();
    TaskView *openTasks();
    PersonView *openPersons();
    ShoppingView *openShopping();
    ContextView *openContexts();
    CalendarView *openCalendar();
    void openJournal();
    LanguageView *openLanguages();
    LearningArea *openLearning();
    RssView *openRss();
    SourceView *openSources();
    BooksView *openBooks();
    BookReader *openBook(int id, const QString &title);
    TextCollectionView *openTextEntries();
    MediaView *openMedia();
    GalleryView *openGallery();
    DanceView *openDance();
    void openFitness(int workoutPlanId = 0);
    NutritionView *openNutrition();
    void openVideo(int assetId, const QString &title);
    MusicView *openMusic();
    void openSettings();
    void openDomainNotes();
    void openDomainNode(int nodeId, const QString &title, const DomainView *navigation);

    ApiClient apiClient;
    SpeechController speech;
    ChromeBar *chromeBar = nullptr;
    QStackedLayout *pages;
    QWidget *workspacePage;
    StartupView *startupView;
    int startupPending = 0;
    bool startupFailed = false;
    bool startupQuoteRequested = false;
    WorkspaceManager *workspaceManager;
    QAction *bookImportAction;
    QLabel *toastLabel;
    QTimer *toastTimer;
    bool startupComplete = false;
    bool closeAfterSave = false;
};

#endif //DESKTOP_MAINWINDOW_H
