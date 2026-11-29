#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

void ApiClient::getLiteraryEntries() {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_LITERARY_ENTRIES)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        QJsonDocument response;
        if (readJson(reply, "Zitate und Gedichte laden", response) && response.isObject()) {
            const QJsonObject collection = response.object();
            std::vector<LiteraryEntry> entries;
            for (const QJsonValue &value : collection["entries"].toArray()) {
                const QJsonObject data = value.toObject();
                const QJsonValue categoryId = data["category_id"];
                entries.push_back({
                    .id = data["id"].toInt(),
                    .kind = data["kind"].toString() == "poem" ? LiteraryEntryKind::Poem : LiteraryEntryKind::Quote,
                    .content = data["content"].toString(),
                    .title = data["title"].toString(),
                    .source = data["source"].toString(),
                    .createdAt = QDateTime::fromString(data["created_at"].toString(), Qt::ISODateWithMs).toLocalTime(),
                    .categoryId = categoryId.isDouble() ? std::optional{categoryId.toInt()} : std::nullopt
                });
            }
            std::vector<LiteraryCategory> categories;
            for (const QJsonValue &value : collection["categories"].toArray()) {
                const QJsonObject data = value.toObject();
                categories.push_back({data["id"].toInt(), data["name"].toString()});
            }
            emit literaryEntriesReceived(entries, categories);
        }
        reply->deleteLater();
    });
}

void ApiClient::saveLiteraryEntry(const LiteraryEntry &entry) {
    const bool isPoem = entry.kind == LiteraryEntryKind::Poem;
    QJsonObject body{
        {"kind", isPoem ? "poem" : "quote"},
        {"content", entry.content},
        {"source", entry.source},
        {"category_id", entry.categoryId ? QJsonValue(*entry.categoryId) : QJsonValue::Null}
    };
    if (isPoem) {
        body.insert("title", entry.title);
    }

    if (entry.id == 0) {
        sendChange(PATH_LITERARY_ENTRIES, "POST", body, &ApiClient::literaryEntriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_LITERARY_ENTRIES).arg(entry.id),
                   "PUT", body, &ApiClient::literaryEntriesChanged);
    }
}

void ApiClient::deleteLiteraryEntry(const int id) {
    sendChange(QString("%1/%2").arg(PATH_LITERARY_ENTRIES).arg(id),
               "DELETE", {}, &ApiClient::literaryEntriesChanged);
}

void ApiClient::saveLiteraryCategory(const int id, const QString &name) {
    const QJsonObject body{{"name", name}};
    if (id == 0) {
        sendChange(PATH_LITERARY_CATEGORIES, "POST", body, &ApiClient::literaryEntriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_LITERARY_CATEGORIES).arg(id),
                   "PUT", body, &ApiClient::literaryEntriesChanged);
    }
}

void ApiClient::deleteLiteraryCategory(const int id) {
    sendChange(QString("%1/%2").arg(PATH_LITERARY_CATEGORIES).arg(id),
               "DELETE", {}, &ApiClient::literaryEntriesChanged);
}
