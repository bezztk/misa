#ifndef FRONTEND_BOOK_H
#define FRONTEND_BOOK_H

#include "LiteraryEntry.h"

#include <QDateTime>
#include <QString>

#include <optional>

struct Book {
    QString id;
    QString title;
    QString author;
    QString epubFilePath;
    QString coverFilePath;
    int chapterIndex = 0;
};

struct BookAnnotation {
    int id = 0;
    QString bookId;
    int chapterIndex;
    int startOffset;
    int endOffset;
    QString selectedText;
    QDateTime createdAt;
    std::optional<LiteraryEntryKind> literaryKind;
};

#endif // FRONTEND_BOOK_H
