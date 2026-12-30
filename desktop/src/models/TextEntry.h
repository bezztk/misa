#ifndef DESKTOP_TEXTENTRY_H
#define DESKTOP_TEXTENTRY_H

#include "Tag.h"

#include <QString>

#include <optional>

struct TextPosition {
    int startOffset;
    int endOffset;
};

struct TextEntry {
    int entityId = 0;
    QString content;
    QString title;
    QString author;
    std::optional<int> bookId;
    QString bookTitle;
    std::optional<int> chapterIndex;
    std::optional<TextPosition> position;
    AssignedTags tags;

    bool isFromBook() const { return bookId.has_value() || chapterIndex.has_value(); }
};

#endif // DESKTOP_TEXTENTRY_H
