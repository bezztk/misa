#ifndef DESKTOP_JOURNAL_H
#define DESKTOP_JOURNAL_H

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

struct JournalPeriodType {
    int id;
    QString name;
};

struct JournalPrompt {
    int id = 0;
    int periodTypeId = 0;
    QString title;
};

struct JournalEntry {
    int id = 0;
    std::optional<int> promptId;
    QString content;
    QDate date;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct JournalPrompts {
    std::vector<JournalPeriodType> periodTypes;
    std::vector<JournalPrompt> prompts;
};

struct JournalDay {
    JournalPrompts prompts;
    std::vector<JournalEntry> entries;
};

#endif // DESKTOP_JOURNAL_H
