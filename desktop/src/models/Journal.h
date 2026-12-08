#ifndef DESKTOP_JOURNAL_H
#define DESKTOP_JOURNAL_H

#include "EntityRelation.h"
#include "IconAppearance.h"

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

enum class JournalPeriodType { Daily = 0, Weekly = 1, Monthly = 2, Yearly = 3 };

struct JournalPrompt {
    int id;
    JournalPeriodType periodType;
    QString title;
    IconAppearance icon;
};

struct JournalEntry {
    int id = 0;
    std::optional<int> promptId;
    QString content;
    QString contentEn;
    QString contentTr;
    QDate date;
    QDateTime createdAt;
    QDateTime updatedAt;
    std::vector<EntityRelation> relations;
};

struct JournalMonth {
    std::vector<JournalPrompt> prompts;
    std::vector<JournalEntry> entries;
};

#endif // DESKTOP_JOURNAL_H
