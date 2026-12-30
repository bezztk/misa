#include "ApiClient.h"
#include "../books/Epub.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
Book bookFromJson(const QJsonObject &book) {
    QStringList tags;
    for (const auto &tag : book["tags"].toArray()) {
        tags.append(tag.toString());
    }
    return {
        book["entity_id"].toInt(),
        book["title"].toString(),
        book["author"].toString(),
        book["epub_file_path"].toString(),
        book["cover_file_path"].toString(),
        book["description"].toString(),
        book["language"].toString(),
        book["publication_year"].toInt(),
        book["word_count"].toInt(-1),
        book["chapter_index"].toInt(),
        book["progress_words"].toInt(),
        book["is_read"].toBool(),
        QDateTime::fromString(book["added_at"].toString(), Qt::ISODate),
        QDateTime::fromString(book["last_read_at"].toString(), Qt::ISODate),
        std::move(tags)
    };
}

QJsonValue publicationYear(const int year) {
    return year > 0 ? QJsonValue(year) : QJsonValue(QJsonValue::Null);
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
    const int id, QObject &context, std::function<void(std::optional<Book>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QString("%1/%2").arg(PATH_BOOKS).arg(id))));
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
    const qint64 directoryId, const EpubImport &book, std::function<void()> rejected
) {
    QNetworkRequest request(buildUrl(PATH_BOOKS));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{
        {"directory_id", directoryId}, {"title", book.title}, {"author", book.author},
        {"description", book.description}, {"language", book.language},
        {"publication_year", publicationYear(book.publicationYear)}, {"word_count", book.wordCount},
        {"has_cover", book.hasCover}
    };
    auto *reply = manager.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, rejected = std::move(rejected)] {
        if (requestSucceeded(reply)) {
            emit booksChanged();
        } else if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400) {
            rejected();
        }
        reply->deleteLater();
    });
}

void ApiClient::saveBookMetadata(const Book &book, LoadFinished finished) {
    const QJsonObject body{
        {"action", "metadata"}, {"title", book.title}, {"author", book.author},
        {"description", book.description}, {"language", book.language},
        {"publication_year", publicationYear(book.publicationYear)}
    };
    sendChange(QString("%1/%2").arg(PATH_BOOKS).arg(book.entityId), "PATCH", body, &ApiClient::booksChanged,
        [this, id = book.entityId, title = book.title, author = book.author, finished = std::move(finished)](bool success) {
            if (success) {
                emit bookMetadataChanged(id, title, author);
                emit textEntriesChanged();
            }
            finished(success);
        });
}

void ApiClient::registerBookCover(const int id, LoadFinished finished) {
    sendChange(QString("%1/%2").arg(PATH_BOOKS).arg(id), "PATCH", {{"action", "register_cover"}},
        &ApiClient::booksChanged, std::move(finished));
}

void ApiClient::recordBookOpened(const int id) {
    sendChange(QString("%1/%2/progress").arg(PATH_BOOKS).arg(id), "PATCH", {{"action", "opened"}},
        &ApiClient::booksChanged);
}

void ApiClient::saveBookBookmark(const int id, const int chapterIndex, const int progressWords,
                                const int wordCount, LoadFinished finished) {
    sendChange(QString("%1/%2/progress").arg(PATH_BOOKS).arg(id), "PATCH", {
        {"action", "bookmark"}, {"chapter_index", chapterIndex},
        {"progress_words", progressWords}, {"word_count", wordCount}
    }, &ApiClient::booksChanged, std::move(finished));
}

void ApiClient::markBookRead(const int id, LoadFinished finished) {
    sendChange(QString("%1/%2/progress").arg(PATH_BOOKS).arg(id), "PATCH", {{"action", "mark_read"}},
        &ApiClient::booksChanged, std::move(finished));
}

void ApiClient::deleteBook(const int id, LoadFinished finished) {
    sendChange(QString("%1/%2").arg(PATH_BOOKS).arg(id), "DELETE", {}, &ApiClient::booksChanged,
        [this, finished = std::move(finished)](bool success) {
            if (success) {
                emit textEntriesChanged();
            }
            finished(success);
        });
}
