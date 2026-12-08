#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

void ApiClient::getMeanings(QObject &context, std::function<void(std::vector<Meaning>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_MEANINGS)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Bedeutungen laden", response) || !response.isArray()) {
            return;
        }
        std::vector<Meaning> meanings;
        for (const auto &value : response.array()) {
            const auto data = value.toObject();
            Meaning meaning{data["id"].toInt(), data["title"].toString(), {}};
            for (const auto &item : data["words"].toArray()) {
                const auto word = item.toObject();
                meaning.words.push_back({
                    .id = word["id"].toInt(),
                    .languageCode = word["language_code"].toString(),
                    .term = word["term"].toString(),
                    .exampleSentence = word["example_sentence"].toString(),
                    .explanation = word["explanation"].toString()
                });
            }
            meanings.push_back(std::move(meaning));
        }
        received(std::move(meanings));
    });
}

void ApiClient::saveMeaning(const int id, const QString &title) {
    const QJsonObject body{{"title", title}};
    if (id == 0) {
        sendChange(PATH_MEANINGS, "POST", body, &ApiClient::meaningsChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_MEANINGS).arg(id), "PUT", body, &ApiClient::meaningsChanged);
    }
}

void ApiClient::deleteMeaning(const int id) {
    sendChange(QString("%1/%2").arg(PATH_MEANINGS).arg(id), "DELETE", {}, &ApiClient::meaningsChanged);
}

void ApiClient::saveWord(const int meaningId, const Word &word) {
    const QJsonObject body{
        {"language_code", word.languageCode},
        {"term", word.term},
        {"example_sentence", word.exampleSentence.isEmpty() ? QJsonValue::Null : QJsonValue(word.exampleSentence)},
        {"explanation", word.explanation.isEmpty() ? QJsonValue::Null : QJsonValue(word.explanation)}
    };
    if (word.id == 0) {
        sendChange(QString("%1/%2/words").arg(PATH_MEANINGS).arg(meaningId),
                   "POST", body, &ApiClient::meaningsChanged);
    } else {
        sendChange(QString("/words/%1").arg(word.id), "PUT", body, &ApiClient::meaningsChanged);
    }
}

void ApiClient::deleteWord(const int id) {
    sendChange(QString("/words/%1").arg(id), "DELETE", {}, &ApiClient::meaningsChanged);
}
