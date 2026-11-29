#ifndef FRONTEND_EPUB_H
#define FRONTEND_EPUB_H

#include <QList>
#include <QUrl>

#include <memory>

class QFont;
class QTextDocument;

struct EpubImport {
    QString title;
    QString author;
    QString error;
    bool hasCover = false;
};

struct EpubChapter {
    QString title;
    QUrl entry;
    qint64 contentOffset = -1;
    bool svg = false;
    int volumeId = -1;
    QString volumeTitle;
};

EpubImport importEpub(const QString &source, const QString &file, const QString &coverFile);
void removeEpub(const QString &file, const QString &coverFile);
QList<EpubChapter> loadEpubIndex(const QString &file);
std::unique_ptr<QTextDocument> loadEpubChapter(
    const QString &file, const EpubChapter &chapter, const QFont &font
);

#endif // FRONTEND_EPUB_H
