#ifndef DESKTOP_CALENDARVIEW_H
#define DESKTOP_CALENDARVIEW_H

#include "../models/CalendarEntry.h"
#include "../models/Context.h"
#include "../models/Task.h"

#include <QDate>
#include <QHash>
#include <QWidget>

#include <vector>

class ApiClient;
class QAbstractButton;
class QButtonGroup;
class QLabel;
class QPoint;
class QScrollArea;
class QShowEvent;
class QStackedWidget;

class CalendarView final : public QWidget {
    Q_OBJECT

public:
    explicit CalendarView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();
    void refresh();
    void showEntry(int id);

protected:
    void showEvent(QShowEvent *event) override;

signals:
    void openDomainNodeRequested(int id, const QString &title);

private:
    enum class ViewMode { Day, Week, Month };
    class TimeGrid;

    void showDate(QDate date, ViewMode mode, std::optional<int> entryId = std::nullopt);
    void navigate(int step);
    void renderCalendar();
    void renderRoutineDetails();
    void renderMonth(const std::vector<CalendarEntry> &calendarItems);
    QAbstractButton *createEntryButton(const CalendarEntry &entry, QWidget *parent);
    void openEditDialog(int id);
    void showEntryContextMenu(int id, const QPoint &position);
    [[nodiscard]] const CalendarEntry *findEntry(int id) const;
    [[nodiscard]] const Task *findLinkedTask(const CalendarEntry &entry) const;

    ApiClient &apiClient;
    QDate today = QDate::currentDate();
    QDate selectedDate;
    ViewMode viewMode = ViewMode::Day;
    std::optional<int> pendingEntryId;
    std::optional<int> highlightedEntryId;
    std::vector<CalendarEntry> entries;
    std::vector<CalendarEntry> sessionEntries;
    std::vector<Task> tasks;
    QHash<int, QString> flexiblePeriods;
    std::vector<Context> contexts;
    QLabel *dateLabel;
    QButtonGroup *viewButtons;
    QStackedWidget *pages;
    TimeGrid *grid;
    QScrollArea *monthScroll;
    QScrollArea *routineDetails;
};

#endif // DESKTOP_CALENDARVIEW_H
