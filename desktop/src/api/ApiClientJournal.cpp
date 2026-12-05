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
        .icon = ApiJson::toBytes(data["icon"]),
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

void ApiClient::getJournalEntryDates(
    const QDate &from, const QDate &to, QObject &context,
    std::function<void(const QList<QDate> &)> received
) {
    QUrl url = buildUrl(QStringLiteral("%1/dates").arg(PATH_JOURNAL));
    QUrlQuery query;
    query.addQueryItem("from", from.toString(Qt::ISODate));
    query.addQueryItem("to", to.toString(Qt::ISODate));
    url.setQuery(query);
    auto *reply = manager.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (readJson(reply, "Tagebuchdaten im Kalender laden", response) && response.isArray()) {
            QList<QDate> dates;
            for (const auto &value : response.array()) {
                dates.append(QDate::fromString(value.toString(), Qt::ISODate));
            }
            received(dates);
        }
    });
}

void ApiClient::updateJournalPromptAppearance(const JournalPrompt &prompt) {
    const auto colorValue = [](const QColor &color) {
        return color.isValid() ? QJsonValue(color.name()) : QJsonValue(QJsonValue::Null);
    };
    const QJsonObject body{
        {"icon", prompt.icon.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(ApiJson::fromBytes(prompt.icon))},
        {"background_color", colorValue(prompt.backgroundColor)},
        {"prompt_text_color", colorValue(prompt.promptTextColor)},
        {"entry_text_color", colorValue(prompt.entryTextColor)}
    };
    sendChange(QString("%1/prompts/%2/appearance").arg(PATH_JOURNAL).arg(prompt.id),
               "PUT", body, &ApiClient::journalPromptAppearanceChanged);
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
