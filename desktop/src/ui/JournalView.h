#ifndef DESKTOP_JOURNALVIEW_H
#define DESKTOP_JOURNALVIEW_H

#include "ViewTemplate.h"
#include "../models/Journal.h"

#include <array>

class ApiClient;
class JournalCalendarButton;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

class JournalView final : public ViewTemplate {
public:
    explicit JournalView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct EntryEditor {
        QWidget *panel;
        QPlainTextEdit *input;
        QWidget *entryRow;
        QToolButton *trigger;
    };

    struct Progress {
        int answered = 0;
        int total = 0;
        QString text() const;
    };

    void selectPeriod(JournalPeriodType period, const QDate &date);
    void refresh();
    const JournalEntry *answerFor(const JournalPrompt &prompt, const QDate &date) const;
    Progress progressFor(JournalPeriodType period, const QDate &date) const;
    void updateCalendar();
    void updatePeriodButton(JournalCalendarButton &button, JournalPeriodType period, const QDate &date,
                            const QString &title, bool today = false);
    void renderOverview();
    void renderOverviewGroup(QVBoxLayout &layout, JournalPeriodType period, const QDate &date);
    void renderReflection();
    void renderPrompt(QVBoxLayout &layout, const JournalPrompt &prompt, const JournalEntry *entry);
    void renderVariant(QVBoxLayout &layout, const JournalEntry &entry, const QString &language,
                       const QString &name, const QString &text);
    void renderEntryRelations(QVBoxLayout &layout, const JournalEntry &entry);
    void setAnswerContextMenu(QLabel &answer, int id, const QString &title);
    void addEntryRelationsAction(QMenu &menu, int id, const QString &title);
    void editPromptAppearance(JournalPrompt prompt);
    void editEntry(QVBoxLayout &layout, QWidget *entryRow, QToolButton &trigger, JournalEntry entry,
                   const QString &language = {});
    bool discardEntryEditor();
    void closeEntryEditor();
    void deleteEntry(int id, const QString &language = {});

    ApiClient &apiClient;
    QDate selectedDate;
    QDate visibleMonth;
    JournalPeriodType selectedPeriod = JournalPeriodType::Daily;
    JournalCalendarButton *monthButton;
    JournalCalendarButton *yearButton;
    std::array<JournalCalendarButton *, 6> weekButtons{};
    std::array<JournalCalendarButton *, 42> dayButtons{};
    QScrollArea *overview;
    QScrollArea *scroll;
    std::optional<JournalMonth> monthData;
    std::optional<EntryEditor> entryEditor;
    bool refreshAfterEditing = false;
    quint64 requestId = 0;
};

#endif // DESKTOP_JOURNALVIEW_H
