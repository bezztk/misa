#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
std::vector<TextCategory> textCategoriesFromJson(const QJsonArray &data) {
    std::vector<TextCategory> categories;
    for (const QJsonValue &value : data) {
        const QJsonObject category = value.toObject();
        categories.push_back({category["id"].toInt(), category["name"].toString()});
    }
    return categories;
}

std::optional<int> optionalInt(const QJsonValue &value) {
    return value.isDouble() ? std::optional{value.toInt()} : std::nullopt;
}

TextEntry textEntryFromJson(const QJsonObject &data) {
    const QString kind = data["kind"].toString();
    const auto start = optionalInt(data["start_offset"]);
    const auto end = optionalInt(data["end_offset"]);
    return {
        .id = data["id"].toInt(),
        .kind = kind == "quote" ? TextEntryKind::Quote
            : kind == "poem" ? TextEntryKind::Poem : TextEntryKind::Highlight,
        .content = data["content"].toString(),
        .title = data["title"].toString(),
        .author = data["author"].toString(),
        .createdAt = QDateTime::fromString(data["created_at"].toString(), Qt::ISODateWithMs).toLocalTime(),
        .updatedAt = QDateTime::fromString(data["updated_at"].toString(), Qt::ISODateWithMs).toLocalTime(),
        .categoryId = optionalInt(data["category_id"]),
        .bookId = optionalInt(data["book_id"]),
        .bookTitle = data["book_title"].toString(),
        .chapterIndex = optionalInt(data["chapter_index"]),
        .position = start && end ? std::optional{TextPosition{*start, *end}} : std::nullopt
    };
}

QString textEntryKindValue(const TextEntryKind kind) {
    switch (kind) {
        case TextEntryKind::Highlight: return "highlight";
        case TextEntryKind::Quote: return "quote";
        case TextEntryKind::Poem: return "poem";
    }
    Q_UNREACHABLE();
}
}

void ApiClient::getTextEntries(std::function<void(const std::vector<TextEntry> &)> received) {
    auto *reply = getData(PATH_TEXT_ENTRIES, static_cast<bool>(received));
    connect(reply, &QNetworkReply::finished, this, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Textsammlung laden", response) && response.isObject()) {
            const QJsonObject collection = response.object();
            std::vector<TextEntry> entries;
            for (const QJsonValue &value : collection["entries"].toArray()) {
                entries.push_back(textEntryFromJson(value.toObject()));
            }
            if (received) {
                received(entries);
            } else {
                emit textEntriesReceived(entries, textCategoriesFromJson(collection["categories"].toArray()));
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

void ApiClient::getTextCategories(
    QObject &context, std::function<void(std::vector<TextCategory>)> received
) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_TEXT_CATEGORIES)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Textkategorien laden", response) && response.isArray()) {
            received(textCategoriesFromJson(response.array()));
        }
    });
}

void ApiClient::saveTextEntry(const TextEntry &entry) {
    QJsonObject body{
        {"kind", textEntryKindValue(entry.kind)},
        {"title", entry.title},
        {"category_id", entry.categoryId ? QJsonValue(*entry.categoryId) : QJsonValue::Null}
    };
    if (entry.id == 0 || !entry.isFromBook()) {
        body.insert("content", entry.content);
    }
    if (!entry.isFromBook()) {
        body.insert("author", entry.author);
    }
    if (entry.id == 0) {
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
        sendChange(QString("%1/%2").arg(PATH_TEXT_ENTRIES).arg(entry.id),
                   "PUT", body, &ApiClient::textEntriesChanged);
    }
}

void ApiClient::deleteTextEntry(const int id) {
    sendChange(QString("%1/%2").arg(PATH_TEXT_ENTRIES).arg(id),
               "DELETE", {}, &ApiClient::textEntriesChanged);
}

void ApiClient::saveTextCategory(const int id, const QString &name) {
    const QJsonObject body{{"name", name}};
    if (id == 0) {
        sendChange(PATH_TEXT_CATEGORIES, "POST", body, &ApiClient::textEntriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_TEXT_CATEGORIES).arg(id),
                   "PUT", body, &ApiClient::textEntriesChanged);
    }
}

void ApiClient::deleteTextCategory(const int id) {
    sendChange(QString("%1/%2").arg(PATH_TEXT_CATEGORIES).arg(id),
               "DELETE", {}, &ApiClient::textEntriesChanged);
}
