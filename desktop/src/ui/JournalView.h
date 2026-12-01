#ifndef DESKTOP_JOURNALVIEW_H
#define DESKTOP_JOURNALVIEW_H

#include "../models/Journal.h"

#include <QWidget>

class ApiClient;
class DateTimeButton;
class QScrollArea;
class QVBoxLayout;

class JournalView final : public QWidget {
public:
    explicit JournalView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refresh();
    void clearContent();
    void render(const JournalDay &day);
    void renderPeriod(QVBoxLayout &layout, JournalPeriodType period, const QString &title, const JournalDay &day);
    void renderPrompt(QVBoxLayout &layout, const JournalPrompt *prompt, const std::vector<JournalEntry> &entries);
    void editPromptAppearance(JournalPrompt prompt);
    void editEntry(JournalEntry entry);
    void deleteEntry(int id);

    ApiClient &apiClient;
    DateTimeButton *dateButton;
    QScrollArea *scroll;
    quint64 requestId = 0;
};

#endif // DESKTOP_JOURNALVIEW_H
