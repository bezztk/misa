#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
Book bookFromJson(const QJsonObject &book) {
    return {
        book["id"].toString(),
        book["title"].toString(),
        book["author"].toString(),
        book["epub_file_path"].toString(),
        book["cover_file_path"].toString(),
        book["chapter_index"].toInt()
    };
}

BookAnnotation annotationFromJson(const QJsonObject &data) {
    BookAnnotation annotation{
        .id = data["id"].toInt(),
        .bookId = data["book_id"].toString(),
        .chapterIndex = data["chapter_index"].toInt(),
        .startOffset = data["start_offset"].toInt(),
        .endOffset = data["end_offset"].toInt(),
        .selectedText = data["selected_text"].toString(),
        .createdAt = QDateTime::fromString(data["created_at"].toString(), Qt::ISODateWithMs).toLocalTime()
    };
    const QString kind = data["literary_kind"].toString();
    if (kind == "quote") {
        annotation.literaryKind = LiteraryEntryKind::Quote;
    } else if (kind == "poem") {
        annotation.literaryKind = LiteraryEntryKind::Poem;
    }
    return annotation;
}
}

void ApiClient::getBooks(QObject &context, std::function<void(QList<Book>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_BOOKS)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Bücher laden", response) && response.isArray()) {
            QList<Book> books;
            for (const auto &book : response.array()) {
                books.append(bookFromJson(book.toObject()));
            }
            received(std::move(books));
        }
    });
}

void ApiClient::getBook(
    const QString &id, QObject &context, std::function<void(std::optional<Book>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QString(PATH_BOOKS) + '/' + id)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Buch laden", response) && response.isObject()) {
            received(bookFromJson(response.object()));
        } else {
            received(std::nullopt);
        }
    });
}

void ApiClient::createBook(
    const QString &id, const QString &title, const QString &author, const bool hasCover,
    std::function<void()> rejected
) {
    QNetworkRequest request(buildUrl(PATH_BOOKS));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{{"id", id}, {"title", title}, {"author", author}, {"has_cover", hasCover}};
    auto *reply = manager.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, rejected = std::move(rejected)] {
        if (requestSucceeded(reply)) {
            emit bookCreated();
        } else if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400) {
            rejected();
        }
        reply->deleteLater();
    });
}

void ApiClient::updateBookChapter(const QString &id, const int chapterIndex, LoadFinished finished) {
    sendChange(QString(PATH_BOOKS) + '/' + id, "PATCH", {{"chapter_index", chapterIndex}},
               nullptr, std::move(finished));
}

QString ApiClient::bookChapterAnnotationsPath(const QString &bookId, const int chapterIndex) {
    return QString("%1/%2/chapters/%3/annotations").arg(PATH_BOOKS, bookId).arg(chapterIndex);
}

void ApiClient::getBookAnnotations(
    const QString &bookId, const int chapterIndex, QObject &context,
    std::function<void(QList<BookAnnotation>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(bookChapterAnnotationsPath(bookId, chapterIndex))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Buchmarkierungen laden", response) && response.isArray()) {
            QList<BookAnnotation> annotations;
            for (const auto &value : response.array()) {
                annotations.append(annotationFromJson(value.toObject()));
            }
            received(std::move(annotations));
        }
    });
}

void ApiClient::createBookAnnotation(
    const BookAnnotation &annotation, const std::optional<LiteraryEntry> &entry
) {
    QJsonObject body{
        {"start_offset", annotation.startOffset},
        {"end_offset", annotation.endOffset},
        {"selected_text", annotation.selectedText}
    };
    if (entry) {
        body.insert("literary_entry", literaryEntryJson(*entry));
    }
    sendChange(bookChapterAnnotationsPath(annotation.bookId, annotation.chapterIndex), "POST", body,
        entry ? &ApiClient::literaryEntriesChanged : nullptr,
        [this, bookId = annotation.bookId, chapter = annotation.chapterIndex](const bool success) {
            if (success) {
                emit bookAnnotationsChanged(bookId, chapter);
            }
        });
}

void ApiClient::deleteBookAnnotation(const BookAnnotation &annotation) {
    const QString path = QString("%1/%2/annotations/%3").arg(PATH_BOOKS, annotation.bookId).arg(annotation.id);
    sendChange(path, "DELETE", {}, nullptr,
        [this, bookId = annotation.bookId, chapter = annotation.chapterIndex](const bool success) {
            if (success) {
                emit bookAnnotationsChanged(bookId, chapter);
            }
        });
}
