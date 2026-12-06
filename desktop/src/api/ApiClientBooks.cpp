#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
Book bookFromJson(const QJsonObject &book) {
    return {
        book["id"].toInt(),
        book["title"].toString(),
        book["author"].toString(),
        book["epub_file_path"].toString(),
        book["cover_file_path"].toString(),
        book["chapter_index"].toInt()
    };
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
    const qint64 directoryId, const QString &title, const QString &author, const bool hasCover,
    std::function<void()> rejected
) {
    QNetworkRequest request(buildUrl(PATH_BOOKS));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{
        {"directory_id", directoryId}, {"title", title}, {"author", author}, {"has_cover", hasCover}
    };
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

void ApiClient::updateBookChapter(const int id, const int chapterIndex, LoadFinished finished) {
    sendChange(QString("%1/%2").arg(PATH_BOOKS).arg(id), "PATCH", {{"chapter_index", chapterIndex}},
               nullptr, std::move(finished));
}
