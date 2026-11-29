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

#include <utility>

namespace {
const QUrl archiveRoot("epub:/");

using ChapterTitles = QHash<QUrl, QHash<QString, QString>>;

struct ManifestItem {
    QUrl url;
    QString mediaType;
};

class EpubArchive {
public:
    explicit EpubArchive(const QString &file);
    QByteArray read(const QUrl &url) const;
    ChapterTitles chapterTitles() const;

    QString title;
    QString author;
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
    while (package.readNextStartElement()) {
        if (package.name() == u"metadata") {
            while (package.readNextStartElement()) {
                if (package.name() == u"title" && title.isEmpty()) {
                    title = package.readElementText().simplified();
                } else if (package.name() == u"creator") {
                    authors.append(package.readElementText().simplified());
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

ChapterTitles EpubArchive::chapterTitles() const {
    ChapterTitles titles;
    const auto addTitle = [&titles](const QUrl &target, const QString &title) {
        titles[target.adjusted(QUrl::RemoveFragment)].insert(target.fragment(QUrl::FullyDecoded), title);
    };
    if (!navigation.isEmpty()) {
        const QByteArray data = read(navigation);
        QXmlStreamReader xml(data);
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != u"nav"
                || !xml.attributes().value("http://www.idpf.org/2007/ops", "type")
                    .toString().simplified().split(' ').contains("toc")) {
                continue;
            }
            int depth = 1;
            while (!xml.atEnd() && depth > 0) {
                if (xml.readNext() == QXmlStreamReader::StartElement) {
                    if (xml.name() == u"a") {
                        const QUrl target = navigation.resolved(QUrl(xml.attributes().value("href").toString()));
                        addTitle(target, xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified());
                    } else {
                        ++depth;
                    }
                } else if (xml.isEndElement()) {
                    --depth;
                }
            }
            break;
        }
    } else if (!ncx.isEmpty()) {
        const QByteArray data = read(ncx);
        QXmlStreamReader xml(data);
        QString label;
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"navMap") {
                break;
            }
        }
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isEndElement() && xml.name() == u"navMap") {
                break;
            }
            if (!xml.isStartElement()) {
                continue;
            }
            if (xml.name() == u"navPoint") {
                label.clear();
            } else if (xml.name() == u"text") {
                label = xml.readElementText().simplified();
            } else if (xml.name() == u"content" && !label.isEmpty()) {
                addTitle(ncx.resolved(QUrl(xml.attributes().value("src").toString())), label);
                label.clear();
            }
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
    QString title;
    QString openingTags;
    QString closingTags;
};

class ChapterEntityResolver final : public QXmlStreamEntityResolver {
public:
    QString resolveUndeclaredEntity(const QString &name) override {
        return name == "nbsp" ? QString(' ') : QString(QChar::ReplacementCharacter);
    }
};

QList<ChapterBoundary> chapterBoundaries(const QString &html, const QHash<QString, QString> &titles) {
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
            QString title = anchor.isEmpty() ? QString() : titles.value(anchor.toString());
            if (!title.isEmpty()) {
                if (!hasContent) {
                    boundaries.last().title = std::move(title);
                } else {
                    // Include ancestor tags so each slice retains its stylesheet selectors.
                    ChapterBoundary boundary{start, std::move(title), {}, {}};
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

    // The file starts with the index offset. Only XHTML split across chapters is stored before it.
    QDataStream stream(&output);
    stream.setVersion(QDataStream::Qt_6_0);
    stream << qint64(0);
    QList<EpubChapter> chapters;
    const auto titlesByEntry = archive.chapterTitles();
    const auto addChapter = [&chapters](QString title, const ManifestItem &item, const qint64 offset) {
        if (title.isEmpty()) {
            title = QString("Kapitel %1").arg(chapters.size() + 1);
        }
        chapters.append({std::move(title), item.url, offset, item.mediaType == "image/svg+xml"});
    };

    for (const auto &item : archive.spine) {
        const auto titles = titlesByEntry.value(item.url);
        QString title = titles.value(QString());
        const bool hasAnchors = !titles.isEmpty() && (titles.size() > 1 || !titles.contains(QString()));
        if (item.mediaType == "image/svg+xml" || (!hasAnchors && !title.isEmpty())) {
            addChapter(std::move(title), item, -1);
            continue;
        }

        const QByteArray data = archive.read(item.url);
        if (data.isEmpty()) {
            return {};
        }
        const QString html = decodeHtml(data);
        const auto boundaries = hasAnchors ? chapterBoundaries(html, titles) : QList<ChapterBoundary>{};
        if (!boundaries.isEmpty()) {
            title = boundaries.first().title;
        }
        if (title.isEmpty()) {
            title = heading(html);
        }
        if (boundaries.size() <= 2) {
            addChapter(std::move(title), item, -1);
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
            addChapter(i == 0 ? title : start.title, item, output.pos());
            stream << section.toUtf8();
        }
    }

    const qint64 offset = output.pos();
    stream << quint32(chapters.size());
    for (const auto &chapter : std::as_const(chapters)) {
        stream << chapter.title << chapter.entry << chapter.contentOffset << chapter.svg;
    }
    if (!output.seek(0)) {
        return {};
    }
    stream << offset;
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

EpubImport importEpub(const QString &source, const QString &file, const QString &coverFile) {
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) || !QFile::copy(source, file)) {
        return {.error = "Die EPUB-Datei konnte nicht gespeichert werden."};
    }

    EpubImport result;
    {
        const EpubArchive archive(file);
        if (writeChapterIndex(archive, file).isEmpty()) {
            result.error = "Die Kapitel der EPUB-Datei konnten nicht aufbereitet werden.";
        } else {
            const QImage image = QImage::fromData(archive.read(archive.cover));
            result = {.title = archive.title, .author = archive.author, .hasCover = !image.isNull()};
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

void removeEpub(const QString &file, const QString &coverFile) {
    QFile::remove(indexPath(file));
    QFile::remove(file);
    QFile::remove(coverFile);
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
        stream >> chapter.title >> chapter.entry >> chapter.contentOffset >> chapter.svg;
        chapters.append(std::move(chapter));
    }
    return stream.status() == QDataStream::Ok ? chapters : QList<EpubChapter>{};
}

std::unique_ptr<QTextDocument> loadEpubChapter(
    const QString &file, const EpubChapter &chapter, const QFont &font, const int margin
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
    document->setDocumentMargin(margin);
    document->setBaseUrl(chapter.entry);
    document->setHtml(chapterHtml(std::move(html)));
    prepareImages(*document);
    document->finishLoading();
    document->moveToThread(nullptr);
    return document;
}
