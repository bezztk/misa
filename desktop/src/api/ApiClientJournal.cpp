#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

#include <utility>

namespace {
JournalPrompts journalPromptsFromJson(const QJsonObject &data) {
    JournalPrompts result;
    for (const auto &value : data["period_types"].toArray()) {
        const auto period = value.toObject();
        result.periodTypes.push_back({period["id"].toInt(), period["name"].toString()});
    }
    for (const auto &value : data["prompts"].toArray()) {
        const auto prompt = value.toObject();
        result.prompts.push_back({
            prompt["id"].toInt(), prompt["period_type_id"].toInt(), prompt["title"].toString()
        });
    }
    return result;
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
        if (readJson(reply, "Journal laden", response) && response.isObject()) {
            const auto journal = response.object();
            JournalDay day{.prompts = journalPromptsFromJson(journal)};
            for (const auto &value : journal["entries"].toArray()) {
                day.entries.push_back(journalEntryFromJson(value.toObject()));
            }
            received(std::move(day));
        }
    });
}

void ApiClient::getJournalPrompts(QObject &context, std::function<void(JournalPrompts)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_JOURNAL_PROMPTS)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Journal-Fragen laden", response) && response.isObject()) {
            received(journalPromptsFromJson(response.object()));
        }
    });
}

void ApiClient::saveJournalPrompt(const JournalPrompt &prompt) {
    QJsonObject body{{"title", prompt.title}};
    if (prompt.id == 0) {
        body.insert("period_type_id", prompt.periodTypeId);
        sendChange(PATH_JOURNAL_PROMPTS, "POST", body, &ApiClient::journalPromptsChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_JOURNAL_PROMPTS).arg(prompt.id),
                   "PATCH", body, &ApiClient::journalPromptsChanged);
    }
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
