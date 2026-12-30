#ifndef DESKTOP_BOOK_H
#define DESKTOP_BOOK_H

#include <QDateTime>
#include <QString>
#include <QStringList>

struct Book {
    int entityId = 0;
    QString title;
    QString author;
    QString epubFilePath;
    QString coverFilePath;
    QString description;
    QString language;
    int publicationYear = 0;
    int wordCount = -1;
    int chapterIndex = 0;
    int progressWords = 0;
    bool isRead = false;
    QDateTime addedAt;
    QDateTime lastReadAt;
    QStringList tags;

    double progress() const {
        return wordCount > 0 ? double(progressWords) / wordCount : 0.0;
    }

    int progressPercent() const {
        if (isRead) return 100;
        return wordCount > 0 ? qMin(99, int(100 * qint64(progressWords) / wordCount)) : 0;
    }
};

#endif // DESKTOP_BOOK_H
