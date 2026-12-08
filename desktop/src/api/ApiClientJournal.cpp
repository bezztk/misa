#include "ApiClient.h"
#include "ApiJson.h"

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
        .icon = ApiJson::toIconAppearance(data)
    };
}

JournalEntry journalEntryFromJson(const QJsonObject &data) {
    const auto promptId = data["prompt_id"];
    return {
        .id = data["id"].toInt(),
        .promptId = promptId.isDouble() ? std::optional{promptId.toInt()} : std::nullopt,
        .content = data["content"].toString(),
        .contentEn = data["content_en"].toString(),
        .contentTr = data["content_tr"].toString(),
        .date = QDate::fromString(data["date"].toString(), Qt::ISODate),
        .createdAt = QDateTime::fromString(data["created_at"].toString(), Qt::ISODateWithMs).toLocalTime(),
        .updatedAt = QDateTime::fromString(data["updated_at"].toString(), Qt::ISODateWithMs).toLocalTime()
    };
}
}

void ApiClient::getJournalMonth(
    const QDate &month, QObject &context, std::function<void(JournalMonth)> received
) {
    QUrl url = buildUrl(PATH_JOURNAL);
    QUrlQuery query;
    query.addQueryItem("month", month.toString(Qt::ISODate));
    url.setQuery(query);
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Tagebuch laden", response) && response.isObject()) {
            const auto journal = response.object();
            JournalMonth data;
            for (const auto &value : journal["prompts"].toArray()) {
                data.prompts.push_back(journalPromptFromJson(value.toObject()));
            }
            for (const auto &value : journal["entries"].toArray()) {
                const auto object = value.toObject();
                auto entry = journalEntryFromJson(object);
                entry.relations = parseRelations(object["relations"].toArray());
                data.entries.push_back(std::move(entry));
            }
            received(std::move(data));
        }
    });
}

void ApiClient::updateJournalPromptAppearance(const JournalPrompt &prompt) {
    sendChange(QString("%1/prompts/%2/appearance").arg(PATH_JOURNAL).arg(prompt.id),
               "PUT", ApiJson::fromIconAppearance(prompt.icon), &ApiClient::journalPromptAppearanceChanged);
}

void ApiClient::saveJournalEntry(const JournalEntry &entry, std::function<void(bool)> finished) {
    QJsonObject body{{"content", entry.content}};
    if (entry.id == 0) {
        body.insert("prompt_id", entry.promptId ? QJsonValue(*entry.promptId) : QJsonValue::Null);
        body.insert("date", entry.date.toString(Qt::ISODate));
        sendChange(PATH_JOURNAL_ENTRIES, "POST", body, &ApiClient::journalEntriesChanged, std::move(finished));
    } else {
        sendChange(QString("%1/%2").arg(PATH_JOURNAL_ENTRIES).arg(entry.id),
                   "PATCH", body, &ApiClient::journalEntriesChanged, std::move(finished));
    }
}

void ApiClient::deleteJournalEntry(const int id) {
    sendChange(QString("%1/%2").arg(PATH_JOURNAL_ENTRIES).arg(id),
               "DELETE", {}, &ApiClient::journalEntriesChanged);
}

void ApiClient::saveJournalVariant(const int id, const QString &language, const QString &content,
                                   std::function<void(bool)> finished) {
    sendChange(QString("%1/%2/variants/%3").arg(PATH_JOURNAL_ENTRIES).arg(id).arg(language),
               "PUT", {{"content", content}}, &ApiClient::journalEntriesChanged, std::move(finished));
}

void ApiClient::deleteJournalVariant(const int id, const QString &language) {
    sendChange(QString("%1/%2/variants/%3").arg(PATH_JOURNAL_ENTRIES).arg(id).arg(language),
               "DELETE", {}, &ApiClient::journalEntriesChanged);
}
