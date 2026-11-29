#ifndef FRONTEND_LITERARYENTRY_H
#define FRONTEND_LITERARYENTRY_H

#include <QDateTime>
#include <QString>

#include <optional>

enum class LiteraryEntryKind { Quote, Poem };

struct LiteraryEntry {
    int id = 0;
    LiteraryEntryKind kind;
    QString content;
    QString title;
    QString source;
    QDateTime createdAt;
    std::optional<int> categoryId;
};

struct LiteraryCategory {
    int id;
    QString name;
};

#endif // FRONTEND_LITERARYENTRY_H
