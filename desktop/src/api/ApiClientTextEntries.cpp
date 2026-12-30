#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {

std::optional<int> optionalInt(const QJsonValue &value) {
    return value.isDouble() ? std::optional{value.toInt()} : std::nullopt;
}

TextEntry textEntryFromJson(const QJsonObject &data) {
    const auto start = optionalInt(data["start_offset"]);
    const auto end = optionalInt(data["end_offset"]);
    QStringList tags;
    for (const auto &tag : data["tags"].toArray()) {
        tags.append(tag.toString());
    }
    return {
        .entityId = data["entity_id"].toInt(),
        .content = data["content"].toString(),
        .title = data["title"].toString(),
        .author = data["author"].toString(),
        .bookId = optionalInt(data["book_id"]),
        .bookTitle = data["book_title"].toString(),
        .chapterIndex = optionalInt(data["chapter_index"]),
        .position = start && end ? std::optional{TextPosition{*start, *end}} : std::nullopt,
        .tags = std::move(tags)
    };
}

}

void ApiClient::getTextEntries(std::function<void(const std::vector<TextEntry> &)> received) {
    auto *reply = getData(PATH_TEXT_ENTRIES, static_cast<bool>(received));
    connect(reply, &QNetworkReply::finished, this, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Textsammlung laden", response) && response.isArray()) {
            std::vector<TextEntry> entries;
            for (const QJsonValue &value : response.array()) {
                entries.push_back(textEntryFromJson(value.toObject()));
            }
            if (received) {
                received(entries);
            } else {
                emit textEntriesReceived(entries);
            }
        }
        reply->deleteLater();
    });
}

void ApiClient::getChapterTextEntries(
    const int bookId, const int chapterIndex, QObject &context,
    std::function<void(QList<TextEntry>)> received
) {
    const QString path = QString("%1/%2/chapters/%3/text-entries").arg(PATH_BOOKS).arg(bookId).arg(chapterIndex);
    auto *reply = manager.get(QNetworkRequest(buildUrl(path)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Texteinträge zum Kapitel laden", response) && response.isArray()) {
            QList<TextEntry> entries;
            for (const auto &value : response.array()) {
                entries.append(textEntryFromJson(value.toObject()));
            }
            received(std::move(entries));
        }
    });
}

void ApiClient::saveTextEntry(const TextEntry &entry) {
    QJsonObject body{{"title", entry.title}};
    if (entry.entityId == 0 || !entry.isFromBook()) {
        body.insert("content", entry.content);
    }
    if (!entry.isFromBook()) {
        body.insert("author", entry.author);
    }
    if (entry.entityId == 0) {
        if (entry.bookId) {
            body.insert("book_id", *entry.bookId);
        }
        if (entry.chapterIndex) {
            body.insert("chapter_index", *entry.chapterIndex);
        }
        if (entry.position) {
            body.insert("start_offset", entry.position->startOffset);
            body.insert("end_offset", entry.position->endOffset);
        }
        sendChange(PATH_TEXT_ENTRIES, "POST", body, &ApiClient::textEntriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_TEXT_ENTRIES).arg(entry.entityId),
                   "PUT", body, &ApiClient::textEntriesChanged);
    }
}

void ApiClient::deleteTextEntry(const int entityId) {
    sendChange(QString("%1/%2").arg(PATH_TEXT_ENTRIES).arg(entityId),
               "DELETE", {}, &ApiClient::textEntriesChanged);
}
