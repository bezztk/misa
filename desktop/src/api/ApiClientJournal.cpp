#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

#include <utility>

namespace {
JournalPrompt journalPromptFromJson(const QJsonObject &data) {
    return {
        .id = data["id"].toInt(),
        .periodType = static_cast<JournalPeriodType>(data["period_type"].toInt(-1)),
        .title = data["title"].toString(),
        .icon = data["icon"].toString(),
        .backgroundColor = QColor(data["background_color"].toString()),
        .promptTextColor = QColor(data["prompt_text_color"].toString()),
        .entryTextColor = QColor(data["entry_text_color"].toString())
    };
}

JournalEntry journalEntryFromJson(const QJsonObject &data) {
    const auto promptId = data["prompt_id"];
    return {
        .id = data["id"].toInt(),
        .promptId = promptId.isDouble() ? std::optional{promptId.toInt()} : std::nullopt,
        .content = data["content"].toString(),
        .date = QDate::fromString(data["date"].toString(), Qt::ISODate),
        .createdAt = QDateTime::fromString(data["created_at"].toString(), Qt::ISODateWithMs).toLocalTime(),
        .updatedAt = QDateTime::fromString(data["updated_at"].toString(), Qt::ISODateWithMs).toLocalTime()
    };
}
}

void ApiClient::getJournal(
    const QDate &date, QObject &context, std::function<void(JournalDay)> received
) {
    QUrl url = buildUrl(PATH_JOURNAL);
    QUrlQuery query;
    query.addQueryItem("date", date.toString(Qt::ISODate));
    url.setQuery(query);
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Tagebuch laden", response) && response.isObject()) {
            const auto journal = response.object();
            JournalDay day;
            for (const auto &value : journal["prompts"].toArray()) {
                day.prompts.push_back(journalPromptFromJson(value.toObject()));
            }
            for (const auto &value : journal["entries"].toArray()) {
                day.entries.push_back(journalEntryFromJson(value.toObject()));
            }
            received(std::move(day));
        }
    });
}

void ApiClient::saveJournalEntry(const JournalEntry &entry) {
    QJsonObject body{{"content", entry.content}};
    if (entry.id == 0) {
        body.insert("prompt_id", entry.promptId ? QJsonValue(*entry.promptId) : QJsonValue::Null);
        body.insert("date", entry.date.toString(Qt::ISODate));
        sendChange(PATH_JOURNAL_ENTRIES, "POST", body, &ApiClient::journalEntriesChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_JOURNAL_ENTRIES).arg(entry.id),
                   "PATCH", body, &ApiClient::journalEntriesChanged);
    }
}

void ApiClient::deleteJournalEntry(const int id) {
    sendChange(QString("%1/%2").arg(PATH_JOURNAL_ENTRIES).arg(id),
               "DELETE", {}, &ApiClient::journalEntriesChanged);
}
