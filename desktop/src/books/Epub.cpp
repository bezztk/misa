#include "Epub.h"

#include <QtCore/private/qzipreader_p.h>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringConverter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QXmlStreamReader>

#include <numeric>
#include <utility>

namespace {
const QUrl archiveRoot("epub:/");
constexpr quint32 chapterIndexFormat = 0x4D495302;

struct ChapterNavigation {
    QString title;
    int volumeId = -1;
    QString volumeTitle;
};

using ChapterToc = QHash<QUrl, QHash<QString, ChapterNavigation>>;

struct ManifestItem {
    QUrl url;
    QString mediaType;
};

class EpubArchive {
public:
    explicit EpubArchive(const QString &file);
    QByteArray read(const QUrl &url) const;
    ChapterToc chapterNavigation() const;

    QString title;
    QString author;
    QString description;
    QString language;
    int publicationYear = 0;
    QUrl cover;
    QList<ManifestItem> spine;

private:
    QZipReader zip;
    QUrl navigation;
    QUrl ncx;
};

QByteArray readArchiveEntry(const QZipReader &zip, const QUrl &url) {
    if (url.scheme() != archiveRoot.scheme() || !url.authority().isEmpty()) {
        return {};
    }
    return zip.fileData(url.path().mid(1));
}

QByteArray EpubArchive::read(const QUrl &url) const {
    return readArchiveEntry(zip, url);
}

EpubArchive::EpubArchive(const QString &file) : zip(file) {
    const QByteArray containerData = read(archiveRoot.resolved(QUrl("META-INF/container.xml")));
    QXmlStreamReader container(containerData);
    QUrl packageUrl;
    while (!container.atEnd()) {
        if (container.readNext() == QXmlStreamReader::StartElement
            && container.name() == u"rootfile") {
            packageUrl = archiveRoot.resolved(QUrl(container.attributes().value("full-path").toString()));
            break;
        }
    }

    const QByteArray packageData = read(packageUrl);
    QXmlStreamReader package(packageData);
    if (!package.readNextStartElement() || package.name() != u"package") {
        return;
    }

    QHash<QString, ManifestItem> manifest;
    QStringList spineIds;
    QStringList authors;
    QString coverId;
    QString ncxId;
    int unqualifiedYear = 0;
    while (package.readNextStartElement()) {
        if (package.name() == u"metadata") {
            while (package.readNextStartElement()) {
                if (package.name() == u"title" && title.isEmpty()) {
                    title = package.readElementText().simplified();
                } else if (package.name() == u"creator") {
                    authors.append(package.readElementText().simplified());
                } else if (package.name() == u"description" && description.isEmpty()) {
                    description = QTextDocumentFragment::fromHtml(
                        package.readElementText(QXmlStreamReader::IncludeChildElements)
                    ).toPlainText().trimmed();
                } else if (package.name() == u"language" && language.isEmpty()) {
                    language = package.readElementText().trimmed();
                } else if (package.name() == u"date") {
                    QString event;
                    for (const auto &attribute : package.attributes()) {
                        if (attribute.name() == u"event") {
                            event = attribute.value().toString();
                        }
                    }
                    static const QRegularExpression datePattern(R"(^([0-9]{4})(?:-|$))");
                    const int year = datePattern.match(package.readElementText().trimmed()).captured(1).toInt();
                    if (event == "publication" && publicationYear == 0) {
                        publicationYear = year;
                    } else if (event.isEmpty() && unqualifiedYear == 0) {
                        unqualifiedYear = year;
                    }
                } else {
                    if (package.name() == u"meta" && package.attributes().value("name") == u"cover") {
                        coverId = package.attributes().value("content").toString();
                    }
                    package.skipCurrentElement();
                }
            }
        } else if (package.name() == u"manifest") {
            while (package.readNextStartElement()) {
                const auto attributes = package.attributes();
                const QUrl url = packageUrl.resolved(QUrl(attributes.value("href").toString()));
                manifest.insert(attributes.value("id").toString(), {url, attributes.value("media-type").toString()});
                const auto properties = attributes.value("properties").toString().simplified().split(' ');
                if (properties.contains("cover-image")) {
                    cover = url;
                }
                if (properties.contains("nav")) {
                    navigation = url;
                }
                package.skipCurrentElement();
            }
        } else if (package.name() == u"spine") {
            ncxId = package.attributes().value("toc").toString();
            while (package.readNextStartElement()) {
                spineIds.append(package.attributes().value("idref").toString());
                package.skipCurrentElement();
            }
        } else {
            package.skipCurrentElement();
        }
    }

    if (package.hasError() || title.isEmpty()) {
        return;
    }
    authors.removeAll(QString());
    author = authors.join(", ");
    if (publicationYear == 0) {
        publicationYear = unqualifiedYear;
    }
    if (cover.isEmpty()) {
        cover = manifest.value(coverId).url;
    }
    ncx = manifest.value(ncxId).url;
    for (const QString &id : spineIds) {
        const ManifestItem item = manifest.value(id);
        if (item.url.scheme() != archiveRoot.scheme() || !item.url.authority().isEmpty()) {
            spine.clear();
            break;
        }
        spine.append(item);
    }
}

ChapterToc EpubArchive::chapterNavigation() const {
    const bool xhtml = !navigation.isEmpty();
    const QUrl &tocUrl = xhtml ? navigation : ncx;
    if (tocUrl.isEmpty()) {
        return {};
    }

    const QByteArray data = read(tocUrl);
    QXmlStreamReader xml(data);
    const QStringView tocTag = xhtml ? u"nav" : u"navMap";
    const QStringView entryTag = xhtml ? u"li" : u"navPoint";
    const auto epubType = [&xml] {
        return xml.attributes().value("http://www.idpf.org/2007/ops", "type")
            .toString().simplified().split(' ');
    };
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == tocTag
            && (!xhtml || epubType().contains("toc"))) {
            break;
        }
    }

    struct TocEntry {
        QString title;
        QUrl target;
        int parent = -1;
        int volume = -1;
        bool hasChildren = false;
        bool markedVolume = false;
        bool containsVolume = false;
    };
    QList<TocEntry> entries;
    QList<int> ancestors;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isEndElement() && xml.name() == tocTag) {
            break;
        }
        if (xml.isEndElement() && xml.name() == entryTag) {
            ancestors.removeLast();
        } else if (xml.isStartElement() && xml.name() == entryTag) {
            const int parent = ancestors.isEmpty() ? -1 : ancestors.last();
            const bool volume = xhtml ? epubType().contains("volume")
                : xml.attributes().value("class").toString().simplified().split(' ').contains("volume");
            if (parent >= 0) {
                entries[parent].hasChildren = true;
            }
            ancestors.append(static_cast<int>(entries.size()));
            entries.append(TocEntry{.parent = parent, .markedVolume = volume});
        } else if (xml.isStartElement() && !ancestors.isEmpty()) {
            auto &entry = entries[ancestors.last()];
            if (xhtml && (xml.name() == u"a" || xml.name() == u"span")) {
                if (xml.name() == u"a") {
                    entry.target = tocUrl.resolved(QUrl(xml.attributes().value("href").toString()));
                }
                entry.markedVolume |= epubType().contains("volume");
                entry.title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            } else if (!xhtml && xml.name() == u"text") {
                entry.title = xml.readElementText().simplified();
            } else if (!xhtml && xml.name() == u"content") {
                entry.target = tocUrl.resolved(QUrl(xml.attributes().value("src").toString()));
            }
        }
    }

    for (qsizetype i = entries.size(); i > 0; --i) {
        const auto &entry = entries[i - 1];
        if (entry.parent >= 0 && (entry.containsVolume || (entry.markedVolume && !entry.title.isEmpty()))) {
            entries[entry.parent].containsVolume = true;
        }
    }

    ChapterToc titles;
    int flatVolume = -1;
    for (int i = 0; i < entries.size(); ++i) {
        auto &entry = entries[i];
        if (!entry.title.isEmpty() && (entry.markedVolume
            || (entry.parent < 0 && entry.hasChildren && !entry.containsVolume))) {
            entry.volume = i;
            if (entry.parent < 0) {
                flatVolume = entry.hasChildren ? -1 : i;
            }
        } else if (entry.parent >= 0) {
            entry.volume = entries[entry.parent].volume;
        } else if (!entry.hasChildren) {
            entry.volume = flatVolume;
        } else {
            flatVolume = -1;
        }
        if (!entry.target.isEmpty()) {
            titles[entry.target.adjusted(QUrl::RemoveFragment)].insert(
                entry.target.fragment(QUrl::FullyDecoded),
                {entry.title, entry.volume, entry.volume >= 0 ? entries[entry.volume].title : QString()}
            );
        }
    }
    return titles;
}

class ChapterDocument final : public QTextDocument {
public:
    explicit ChapterDocument(const QZipReader &zip) : zip(&zip) {}
    void finishLoading() { zip = nullptr; }

protected:
    QVariant loadResource(const int type, const QUrl &name) override {
        if (!zip) {
            return {};
        }
        const QUrl url = baseUrl().resolved(name);
        if (type == StyleSheetResource) {
            const QByteArray css = readArchiveEntry(*zip, url);
            addResource(type, url, css);
            return css;
        }
        if (type == ImageResource) {
            const QImage image = QImage::fromData(readArchiveEntry(*zip, url));
            addResource(type, url, image);
            return image;
        }
        return {};
    }

private:
    const QZipReader *zip;
};

QString decodeHtml(const QByteArray &data) {
    QStringDecoder decode = QStringDecoder::decoderForHtml(data);
    return decode(data);
}

QString chapterHtml(QString html) {
    // EPUB cover pages often wrap a raster image in an SVG with a viewBox.
    static const QRegularExpression svgImage(
        R"epub(<svg\b[^>]*>\s*<(?:svg:)?image\b[^>]*?\b(?:xlink:)?href\s*=\s*)epub"
        R"epub((?:"([^"]*)"|'([^']*)')[^>]*(?:/>|>\s*</(?:svg:)?image\s*>)\s*</svg\s*>)epub",
        QRegularExpression::CaseInsensitiveOption
    );
    auto images = svgImage.globalMatch(html);
    QString withImages;
    qsizetype end = 0;
    while (images.hasNext()) {
        const auto match = images.next();
        QString source = match.capturedView(1).isNull() ? match.captured(2) : match.captured(1);
        withImages += html.sliced(end, match.capturedStart() - end)
            + "<img src=\"" + source.replace('"', "&quot;") + "\">";
        end = match.capturedEnd();
    }
    if (end > 0) {
        html = withImages + html.sliced(end);
    }
    static const QRegularExpression stylesheetWithoutType(
        R"((<link\b)(?=[^>]*\brel\s*=\s*["']stylesheet["'])(?![^>]*\btype\s*=))",
        QRegularExpression::CaseInsensitiveOption
    );
    return html.replace(stylesheetWithoutType, R"(\1 type="text/css")");
}

struct ChapterBoundary {
    qsizetype offset;
    ChapterNavigation navigation;
    QString openingTags;
    QString closingTags;
};

class ChapterEntityResolver final : public QXmlStreamEntityResolver {
public:
    QString resolveUndeclaredEntity(const QString &name) override {
        return name == "nbsp" ? QString(' ') : QString(QChar::ReplacementCharacter);
    }
};

QList<ChapterBoundary> chapterBoundaries(const QString &html, const QHash<QString, ChapterNavigation> &titles) {
    ChapterEntityResolver resolver;
    QXmlStreamReader xml(html);
    xml.setEntityResolver(&resolver);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"body") {
            break;
        }
    }

    QList<ChapterBoundary> boundaries{{xml.characterOffset(), titles.value(QString()), {}, {}}};
    QList<QPair<QString, QStringView>> openElements;
    bool hasContent = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isCharacters() && !xml.isWhitespace()) {
            hasContent = true;
        } else if (xml.isStartElement()) {
            const qsizetype end = xml.characterOffset();
            const qsizetype start = html.lastIndexOf('<', end - 1);
            const auto attributes = xml.attributes();
            auto anchor = attributes.value("id");
            if (anchor.isEmpty() && xml.name() == u"a") {
                anchor = attributes.value("name");
            }
            auto navigation = anchor.isEmpty() ? ChapterNavigation{} : titles.value(anchor.toString());
            if (!navigation.title.isEmpty()) {
                if (!hasContent) {
                    boundaries.last().navigation = std::move(navigation);
                } else {
                    // Include ancestor tags so each slice retains its stylesheet selectors.
                    ChapterBoundary boundary{start, std::move(navigation), {}, {}};
                    for (const auto &[tag, opening] : std::as_const(openElements)) {
                        boundary.openingTags += opening;
                        boundary.closingTags.prepend("</" + tag + '>');
                    }
                    boundaries.append(std::move(boundary));
                    hasContent = false;
                }
            }
            hasContent |= xml.name() == u"img" || xml.name() == u"svg" || xml.name() == u"hr";
            openElements.append({xml.qualifiedName().toString(), QStringView(html).sliced(start, end - start)});
        } else if (xml.isEndElement()) {
            if (openElements.isEmpty()) {
                const qsizetype end = html.lastIndexOf('<', xml.characterOffset() - 1);
                boundaries.append({end, {}, {}, {}});
                return boundaries;
            }
            openElements.removeLast();
        }
    }
    return {};
}

QString heading(const QString &html) {
    static const QRegularExpression firstHeading(
        R"(<h[1-6]\b[^>]*>(.*?)</h[1-6]\s*>)",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption
    );
    return QTextDocumentFragment::fromHtml(firstHeading.match(html).captured(1)).toPlainText().simplified();
}

QString indexPath(const QString &file) {
    return file + ".chapters";
}

QList<EpubChapter> writeChapterIndex(const EpubArchive &archive, const QString &file) {
    if (archive.spine.isEmpty()) {
        return {};
    }
    QSaveFile output(indexPath(file));
    if (!output.open(QIODevice::WriteOnly)) {
        return {};
    }

    // The header locates the index after any XHTML split across chapters.
    QDataStream stream(&output);
    stream.setVersion(QDataStream::Qt_6_0);
    stream << chapterIndexFormat << qint64(0);
    QList<EpubChapter> chapters;
    const auto titlesByEntry = archive.chapterNavigation();
    const auto addChapter = [&chapters](ChapterNavigation navigation, const ManifestItem &item,
                                        const qint64 offset, const QString &html) {
        if (navigation.title.isEmpty()) {
            navigation.title = QString("Kapitel %1").arg(chapters.size() + 1);
        }
        const bool svg = item.mediaType == "image/svg+xml";
        int wordCount = 0;
        if (!svg) {
            QTextDocument document;
            document.setLayoutEnabled(false);
            document.setBaseUrl(item.url);
            document.setHtml(chapterHtml(html));
            wordCount = int(epubWordStarts(document.toRawText()).size());
        }
        chapters.append({std::move(navigation.title), item.url, offset, svg,
                         navigation.volumeId, std::move(navigation.volumeTitle), wordCount});
    };

    for (const auto &item : archive.spine) {
        const auto titles = titlesByEntry.value(item.url);
        auto navigation = titles.value(QString());
        const bool hasAnchors = !titles.isEmpty() && (titles.size() > 1 || !titles.contains(QString()));
        if (item.mediaType == "image/svg+xml") {
            addChapter(std::move(navigation), item, -1, {});
            continue;
        }

        const QByteArray data = archive.read(item.url);
        if (data.isEmpty()) {
            return {};
        }
        const QString html = decodeHtml(data);
        if (!hasAnchors && !navigation.title.isEmpty()) {
            addChapter(std::move(navigation), item, -1, html);
            continue;
        }
        const auto boundaries = hasAnchors ? chapterBoundaries(html, titles) : QList<ChapterBoundary>{};
        if (!boundaries.isEmpty()) {
            navigation = boundaries.first().navigation;
        }
        if (navigation.title.isEmpty()) {
            navigation.title = heading(html);
        }
        if (boundaries.size() <= 2) {
            addChapter(std::move(navigation), item, -1, html);
            continue;
        }

        const QStringView contents(html);
        const QStringView header = contents.first(boundaries.first().offset);
        const QStringView footer = contents.sliced(boundaries.last().offset);
        for (qsizetype i = 0; i + 1 < boundaries.size(); ++i) {
            const auto &start = boundaries[i];
            const auto &end = boundaries[i + 1];
            const QString section = header + start.openingTags
                + contents.sliced(start.offset, end.offset - start.offset) + end.closingTags + footer;
            addChapter(i == 0 ? navigation : start.navigation, item, output.pos(), section);
            stream << section.toUtf8();
        }
    }

    const qint64 offset = output.pos();
    stream << quint32(chapters.size());
    for (const auto &chapter : std::as_const(chapters)) {
        stream << chapter.title << chapter.entry << chapter.contentOffset << chapter.svg
               << chapter.volumeId << chapter.volumeTitle << chapter.wordCount;
    }
    if (!output.seek(0)) {
        return {};
    }
    stream << chapterIndexFormat << offset;
    if (stream.status() != QDataStream::Ok || !output.commit()) {
        return {};
    }
    return chapters;
}

void prepareImages(ChapterDocument &document) {
    struct ImageFormat {
        int position;
        int length;
        QTextImageFormat format;
    };
    QList<ImageFormat> images;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            if (!fragment.charFormat().isImageFormat()) {
                continue;
            }
            auto image = fragment.charFormat().toImageFormat();
            const QUrl url = document.baseUrl().resolved(QUrl(image.name()));
            if (url.scheme() == archiveRoot.scheme() && url.authority().isEmpty()) {
                document.resource(QTextDocument::ImageResource, url);
                image.setName(url.toString(QUrl::FullyEncoded));
            } else {
                image.setName("epub:/");
            }
            image.setMaximumWidth(QTextLength(QTextLength::PercentageLength, 100));
            images.append({fragment.position(), fragment.length(), image});
        }
    }
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    for (const auto &[position, length, format] : std::as_const(images)) {
        cursor.setPosition(position);
        cursor.setPosition(position + length, QTextCursor::KeepAnchor);
        cursor.setCharFormat(format);
    }
    cursor.endEditBlock();
}
}

QList<int> epubWordStarts(const QStringView text) {
    static const QRegularExpression word(R"([\p{L}\p{N}][\p{L}\p{M}\p{N}]*)");
    QList<int> starts;
    auto matches = word.globalMatchView(text);
    while (matches.hasNext()) {
        starts.append(int(matches.next().capturedStart()));
    }
    return starts;
}

EpubImport importEpub(const QString &source, const QString &file, const QString &coverFile) {
    if (!QFile::copy(source, file)) {
        QDir().rmdir(QFileInfo(file).absolutePath());
        return {.error = "Die EPUB-Datei konnte nicht gespeichert werden."};
    }

    EpubImport result;
    {
        const EpubArchive archive(file);
        const auto chapters = writeChapterIndex(archive, file);
        if (chapters.isEmpty()) {
            result.error = "Die Kapitel der EPUB-Datei konnten nicht aufbereitet werden.";
        } else {
            const QImage image = QImage::fromData(archive.read(archive.cover));
            result = {
                .title = archive.title,
                .author = archive.author,
                .description = archive.description,
                .language = archive.language,
                .publicationYear = archive.publicationYear,
                .wordCount = std::accumulate(chapters.begin(), chapters.end(), 0,
                    [](const int total, const EpubChapter &chapter) { return total + chapter.wordCount; }),
                .hasCover = !image.isNull()
            };
            if (result.hasCover) {
                QSaveFile cover(coverFile);
                if (!cover.open(QIODevice::WriteOnly) || !image.save(&cover, "PNG") || !cover.commit()) {
                    result.error = "Das Cover konnte nicht gespeichert werden.";
                }
            }
        }
    }
    if (!result.error.isEmpty()) {
        removeEpub(file, coverFile);
    }
    return result;
}

bool removeEpub(const QString &file, const QString &coverFile) {
    bool removed = true;
    for (const QString &path : {indexPath(file), file, coverFile}) {
        if (QFileInfo::exists(path) && !QFile::remove(path)) {
            removed = false;
        }
    }
    const QString directory = QFileInfo(file).absolutePath();
    return removed && (!QDir(directory).exists() || QDir().rmdir(directory));
}

QList<EpubChapter> loadEpubIndex(const QString &file) {
    QFile input(indexPath(file));
    if (!input.exists()) {
        return writeChapterIndex(EpubArchive(file), file);
    }
    if (!input.open(QIODevice::ReadOnly)) {
        return {};
    }

    QDataStream stream(&input);
    stream.setVersion(QDataStream::Qt_6_0);
    quint32 format = 0;
    stream >> format;
    if (format != chapterIndexFormat) {
        input.close();
        return writeChapterIndex(EpubArchive(file), file);
    }
    qint64 offset = 0;
    stream >> offset;
    if (offset < input.pos() || !input.seek(offset)) {
        return {};
    }
    quint32 count = 0;
    stream >> count;
    QList<EpubChapter> chapters;
    for (quint32 i = 0; i < count && stream.status() == QDataStream::Ok; ++i) {
        EpubChapter chapter;
        stream >> chapter.title >> chapter.entry >> chapter.contentOffset >> chapter.svg
               >> chapter.volumeId >> chapter.volumeTitle >> chapter.wordCount;
        chapters.append(std::move(chapter));
    }
    return stream.status() == QDataStream::Ok ? chapters : QList<EpubChapter>{};
}

std::unique_ptr<QTextDocument> loadEpubChapter(
    const QString &file, const EpubChapter &chapter, const QFont &font
) {
    const QZipReader zip(file);
    QString html;
    if (chapter.svg) {
        html = QString("<img src=\"%1\">").arg(chapter.entry.toString(QUrl::FullyEncoded).toHtmlEscaped());
    } else if (chapter.contentOffset >= 0) {
        QFile input(indexPath(file));
        if (!input.open(QIODevice::ReadOnly) || !input.seek(chapter.contentOffset)) {
            return {};
        }
        QDataStream stream(&input);
        stream.setVersion(QDataStream::Qt_6_0);
        QByteArray section;
        stream >> section;
        if (stream.status() != QDataStream::Ok) {
            return {};
        }
        html = QString::fromUtf8(section);
    } else {
        html = decodeHtml(readArchiveEntry(zip, chapter.entry));
    }
    if (html.isEmpty()) {
        return {};
    }

    auto document = std::make_unique<ChapterDocument>(zip);
    document->setLayoutEnabled(false);
    document->setUndoRedoEnabled(false);
    document->setDefaultFont(font);
    document->setBaseUrl(chapter.entry);
    document->setHtml(chapterHtml(std::move(html)));
    prepareImages(*document);
    document->finishLoading();
    return document;
}
