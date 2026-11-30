#ifndef DESKTOP_JOURNALVIEW_H
#define DESKTOP_JOURNALVIEW_H

#include "../models/Journal.h"

#include <QWidget>

class ApiClient;
class DateTimeButton;
class QListWidget;
class QPushButton;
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
    void renderPeriod(QVBoxLayout &layout, const JournalPeriodType &period, const JournalDay &day);
    void renderPrompt(QVBoxLayout &layout, const QString &title, std::optional<int> promptId,
                      bool showDate, const std::vector<JournalEntry> &entries);
    void editEntry(JournalEntry entry);
    void deleteEntry(int id);

    ApiClient &apiClient;
    DateTimeButton *dateButton;
    QScrollArea *scroll;
    quint64 requestId = 0;
};

class JournalPromptView final : public QWidget {
public:
    explicit JournalPromptView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refresh();
    void editSelectedPrompt();
    void editPrompt(JournalPrompt prompt = {});

    ApiClient &apiClient;
    QListWidget *list;
    QPushButton *createButton;
    QPushButton *editButton;
    JournalPrompts data;
    quint64 requestId = 0;
};

#endif // DESKTOP_JOURNALVIEW_H
