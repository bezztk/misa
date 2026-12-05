#ifndef DESKTOP_JOURNAL_H
#define DESKTOP_JOURNAL_H

#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

enum class JournalPeriodType { Daily = 0, Weekly = 1, Monthly = 2, Yearly = 3 };

struct JournalPrompt {
    int id;
    JournalPeriodType periodType;
    QString title;
    QByteArray icon;
    QColor backgroundColor;
    QColor promptTextColor;
    QColor entryTextColor;
};

struct JournalEntry {
    int id = 0;
    std::optional<int> promptId;
    QString content;
    QDate date;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct JournalMonth {
    std::vector<JournalPrompt> prompts;
    std::vector<JournalEntry> entries;
};

#endif // DESKTOP_JOURNAL_H
