#ifndef FRONTEND_TEXTENTRY_H
#define FRONTEND_TEXTENTRY_H

#include <QDateTime>
#include <QString>

#include <optional>

enum class TextEntryKind { Highlight, Quote, Poem };

struct TextPosition {
    int startOffset;
    int endOffset;
};

struct TextEntry {
    int id = 0;
    TextEntryKind kind = TextEntryKind::Highlight;
    QString content;
    QString title;
    QString author;
    QDateTime createdAt;
    QDateTime updatedAt;
    std::optional<int> categoryId;
    QString bookId;
    QString bookTitle;
    std::optional<int> chapterIndex;
    std::optional<TextPosition> position;

    bool isFromBook() const { return !bookId.isEmpty() || chapterIndex.has_value(); }
};

struct TextCategory {
    int id;
    QString name;
};

#endif // FRONTEND_TEXTENTRY_H
