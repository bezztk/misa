#ifndef DESKTOP_EPUB_H
#define DESKTOP_EPUB_H

#include <QList>
#include <QStringView>
#include <QUrl>

#include <memory>

class QFont;
class QTextDocument;

struct EpubImport {
    QString title;
    QString author;
    QString description;
    QString language;
    QString error;
    int publicationYear = 0;
    int wordCount = 0;
    bool hasCover = false;
};

struct EpubChapter {
    QString title;
    QUrl entry;
    qint64 contentOffset = -1;
    bool svg = false;
    int volumeId = -1;
    QString volumeTitle;
    int wordCount = 0;
};

EpubImport importEpub(const QString &source, const QString &file, const QString &coverFile);
bool removeEpub(const QString &file, const QString &coverFile);
QList<int> epubWordStarts(QStringView text);
QList<EpubChapter> loadEpubIndex(const QString &file);
std::unique_ptr<QTextDocument> loadEpubChapter(
    const QString &file, const EpubChapter &chapter, const QFont &font
);

#endif // DESKTOP_EPUB_H
