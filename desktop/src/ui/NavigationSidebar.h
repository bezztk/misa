#ifndef DESKTOP_NAVIGATIONSIDEBAR_H
#define DESKTOP_NAVIGATIONSIDEBAR_H

#include <QFrame>
#include <QHash>
#include <QIcon>

class ApiClient;
class QAction;
class QLabel;
class QContextMenuEvent;
class QMouseEvent;
class QStackedWidget;
class QToolButton;
class QWidget;

class NavigationCard : public QFrame {
    Q_OBJECT

public:
    explicit NavigationCard(
        const QString &title,
        const QIcon &icon,
        QWidget *parent
    );
    QToolButton *createCompactButton(QWidget *parent);
    void setActive(bool active);

protected:
    void setSubtext(const QString &text);
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

signals:
    void activated();
    void contextMenuRequested(const QPoint &globalPosition);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;

    QString title;
    QIcon cardIcon;
    QWidget *header;
    QLabel *subtextLabel;
    QToolButton *compactButton = nullptr;
};

class TasksNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit TasksNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
    void createRequested();
};

class CalendarNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit CalendarNavigationSection(QWidget *parent = nullptr);

signals:
    void openRequested();
    void createRequested();
    void refreshRequested();
};

class IdeasNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit IdeasNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
    void createRequested();
};

class LearningNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit LearningNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
    void createFlashcardRequested();
    void createSetRequested();
    void refreshRequested();
};

class RssNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit RssNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
    void createFeedRequested();
    void refreshAllRequested();
};

class MediaNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit MediaNavigationSection(QWidget *parent = nullptr);

signals:
    void openRequested();
    void importRequested();
};

class NavigationSidebar final : public QWidget {
    Q_OBJECT

public:
    explicit NavigationSidebar(ApiClient &apiClient, QWidget *parent = nullptr);
    void setExpanded(bool expanded);
    void setActiveView(const QString &key);

signals:
    void openTasksRequested();
    void openPersonsRequested();
    void openShoppingRequested();
    void addShoppingFoodRequested();
    void createProductCategoryRequested();
    void createPurchaseDecisionRequested();
    void createPersonRequested();
    void openContextsRequested();
    void createContextRequested();
    void openCalendarRequested();
    void openJournalRequested();
    void openDecisionJournalRequested();
    void openExperimentsRequested();
    void createExperimentRequested();
    void openSelfImageRequested();
    void createCharacterTraitRequested();
    void createStrengthRequested();
    void createWeaknessRequested();
    void createLifeGoalRequested();
    void createPrincipleRequested();
    void createPersonalRuleRequested();
    void createPersonalBoundaryRequested();
    void toggleSelfImageArchiveRequested();
    void createDecisionRequested();
    void openLanguagesRequested();
    void createExpressionRequested();
    void openIdeasRequested();
    void openLearningRequested();
    void createFlashcardRequested();
    void createLearningSetRequested();
    void openRssRequested();
    void openSourcesRequested();
    void openFilesRequested();
    void createUrlSourceRequested();
    void createDocumentSourceRequested();
    void manageSourceCategoriesRequested();
    void openTextEntriesRequested();
    void openBooksRequested();
    void importBookRequested(QAction &action);
    void createTextEntryRequested();
    void manageTextCategoriesRequested();
    void openMediaRequested();
    void importMediaRequested();
    void openGalleryRequested();
    void openDanceRequested();
    void openFitnessRequested();
    void openNutritionRequested();
    void createRecipeRequested();
    void createWorkoutPlanRequested();
    void importGalleryMediaRequested();
    void addArtworkRequested();
    void importGalleryIconRequested();
    void createGalleryAlbumRequested();
    void openMusicRequested();
    void importMusicRequested();
    void createMusicGenreRequested();
    void createRssFeedRequested();
    void refreshAllRssRequested();
    void createTaskRequested();
    void createCalendarEntryRequested();
    void refreshCalendarRequested();
    void createIdeaRequested();
    void refreshLearningRequested();
    void openDomainNotesRequested();

private:
    QStackedWidget *navigationPages;
    QHash<QString, NavigationCard *> sections;
    NavigationCard *activeSection = nullptr;
};

#endif // DESKTOP_NAVIGATIONSIDEBAR_H
