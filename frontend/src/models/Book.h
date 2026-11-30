#ifndef FRONTEND_BOOK_H
#define FRONTEND_BOOK_H

#include <QString>

struct Book {
    QString id;
    QString title;
    QString author;
    QString epubFilePath;
    QString coverFilePath;
    int chapterIndex = 0;
};

#endif // FRONTEND_BOOK_H
