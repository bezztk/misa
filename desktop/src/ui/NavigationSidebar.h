#ifndef DESKTOP_NAVIGATIONSIDEBAR_H
#define DESKTOP_NAVIGATIONSIDEBAR_H

#include <QAbstractButton>
#include <QHash>
#include <QIcon>

class ApiClient;
class QContextMenuEvent;
class QPaintEvent;
class QWidget;

class NavigationCard : public QAbstractButton {
    Q_OBJECT

public:
    explicit NavigationCard(
        const QString &title,
        const QIcon &icon,
        QWidget *parent
    );
    void setExpanded(bool expanded);
    void setActive(bool active);

protected:
    void setCount(int count, const QString &description = {});
    void paintEvent(QPaintEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

signals:
    void contextMenuRequested(const QPoint &globalPosition);

private:
    QString countText;
    bool expanded = false;
};

class ContextsNavigationSection final : public NavigationCard {
public:
    explicit ContextsNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);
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

class LearningNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit LearningNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
};

class RssNavigationSection final : public NavigationCard {
    Q_OBJECT

public:
    explicit RssNavigationSection(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void openRequested();
};

class NavigationSidebar final : public QWidget {
    Q_OBJECT

public:
    explicit NavigationSidebar(ApiClient &apiClient, QWidget *parent = nullptr);
    void setExpanded(bool expanded);
    void setActiveView(const QString &key);

signals:
    void openPersonsRequested();
    void openShoppingRequested();
    void openContextsRequested();
    void openCalendarRequested();
    void openJournalRequested();
    void openLanguagesRequested();
    void openLearningRequested();
    void openRssRequested();
    void openSourcesRequested();
    void openTextEntriesRequested();
    void openBooksRequested();
    void openMediaRequested();
    void openGalleryRequested();
    void openDanceRequested();
    void openFitnessRequested();
    void openNutritionRequested();
    void openMusicRequested();
    void createCalendarEntryRequested();
    void refreshCalendarRequested();
    void openDomainNotesRequested();

private:
    QHash<QString, NavigationCard *> sections;
    NavigationCard *activeSection = nullptr;
};

#endif // DESKTOP_NAVIGATIONSIDEBAR_H
