#ifndef DESKTOP_JOURNALVIEW_H
#define DESKTOP_JOURNALVIEW_H

#include "../models/Journal.h"

#include <QWidget>

#include <array>

class ApiClient;
class DateTimeButton;
class QPlainTextEdit;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

class JournalView final : public QWidget {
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

    void refresh();
    void clearContent();
    void render(const JournalDay &day);
    void renderPeriod(QVBoxLayout &layout, JournalPeriodType period, const QString &title, const JournalDay &day);
    void renderPrompt(QVBoxLayout &layout, const JournalPrompt &prompt, const std::vector<JournalEntry> &entries);
    void editPromptAppearance(JournalPrompt prompt);
    void editEntry(QVBoxLayout &layout, QWidget *entryRow, QToolButton &trigger, JournalEntry entry);
    bool discardEntryEditor();
    void closeEntryEditor();
    void deleteEntry(int id);

    ApiClient &apiClient;
    QDate selectedDate;
    DateTimeButton *dateButton;
    QScrollArea *scroll;
    std::array<bool, 4> expandedPeriods{true, true, true, false};
    std::optional<EntryEditor> entryEditor;
    bool refreshAfterEditing = false;
    quint64 requestId = 0;
};

#endif // DESKTOP_JOURNALVIEW_H
