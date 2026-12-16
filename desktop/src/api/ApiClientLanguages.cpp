#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
std::vector<LanguageOption> parseOptions(const QJsonArray &items) {
    std::vector<LanguageOption> options;
    for (const auto &value : items) {
        const auto item = value.toObject();
        options.push_back({item["id"].toInt(), item["name"].toString()});
    }
    return options;
}

QJsonValue nullableText(const QString &text) {
    return text.isEmpty() ? QJsonValue::Null : QJsonValue(text);
}

QJsonValue nullableId(const int id) {
    return id == 0 ? QJsonValue::Null : QJsonValue(id);
}

Expression parseExpression(const QJsonObject &item) {
    Expression expression{
        .id = item["id"].toInt(),
        .meaningId = item["meaning_id"].toInt(),
        .expressionTypeId = item["expression_type_id"].toInt(),
        .partOfSpeechId = item["part_of_speech_id"].toInt(),
        .explanation = item["explanation"].toString(),
        .translations = {}
    };
    for (std::size_t index = 0; index < expression.translations.size(); ++index) {
        const auto prefix = QString::fromLatin1(expressionLanguages[index].code) + '_';
        expression.translations[index] = {
            .content = item[prefix + "content"].toString(),
            .exampleSentence = item[prefix + "example_sentence"].toString(),
            .noDirectTranslation = item[prefix + "no_direct_translation"].toBool(),
            .usageGoalId = item[prefix + "usage_goal_id"].toInt(),
            .isFavorite = item[prefix + "is_favorite"].toBool()
        };
    }
    return expression;
}
}

void ApiClient::getLanguageData(QObject &context, std::function<void(std::optional<LanguageData>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(PATH_EXPRESSIONS)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Ausdrücke laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto data = response.object();
        LanguageData result;
        result.expressionTypes = parseOptions(data["expression_types"].toArray());
        result.partsOfSpeech = parseOptions(data["parts_of_speech"].toArray());
        result.usageGoals = parseOptions(data["usage_goals"].toArray());

        for (const auto &value : data["contexts"].toArray()) {
            const auto item = value.toObject();
            result.contexts.push_back({item["id"].toInt(), item["name"].toString()});
        }
        for (const auto &value : data["meanings"].toArray()) {
            const auto item = value.toObject();
            result.meanings.push_back({item["id"].toInt(), item["context_id"].toInt(), item["title"].toString()});
        }
        for (const auto &value : data["expressions"].toArray()) {
            const auto item = value.toObject();
            ExpressionRow expression{
                .id = item["id"].toInt(),
                .meaningId = item["meaning_id"].toInt(),
                .expressionTypeId = item["expression_type_id"].toInt(),
                .partOfSpeechId = item["part_of_speech_id"].toInt(),
                .hasExplanation = item["has_explanation"].toBool(),
                .translations = {}
            };
            for (std::size_t index = 0; index < expression.translations.size(); ++index) {
                const auto prefix = QString::fromLatin1(expressionLanguages[index].code) + '_';
                expression.translations[index] = {
                    .content = item[prefix + "content"].toString(),
                    .noDirectTranslation = item[prefix + "no_direct_translation"].toBool(),
                    .usageGoalId = item[prefix + "usage_goal_id"].toInt(),
                    .isFavorite = item[prefix + "is_favorite"].toBool(),
                    .hasExampleSentence = item[prefix + "has_example_sentence"].toBool()
                };
            }
            result.expressions.push_back(std::move(expression));
        }
        received(std::move(result));
    });
}

void ApiClient::getExpression(const int id, QObject &context,
                              std::function<void(std::optional<ExpressionDetails>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QString("%1/%2").arg(PATH_EXPRESSIONS).arg(id))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Ausdruck laden", response) || !response.isObject()) {
            received(std::nullopt);
            return;
        }
        const auto item = response.object();
        received(ExpressionDetails{parseExpression(item), item["related_count"].toInteger()});
    });
}

void ApiClient::getRelatedExpressions(const int id, QObject &context,
                                      std::function<void(std::optional<std::vector<Expression>>)> received) {
    auto *reply = manager.get(QNetworkRequest(buildUrl(QString("%1/%2/related").arg(PATH_EXPRESSIONS).arg(id))));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Weitere Ausdrücke laden", response) || !response.isArray()) {
            received(std::nullopt);
            return;
        }
        std::vector<Expression> expressions;
        for (const auto &value : response.array()) {
            expressions.push_back(parseExpression(value.toObject()));
        }
        received(std::move(expressions));
    });
}

void ApiClient::saveExpression(const Expression &expression, const QString &newMeaningTitle,
                               const int newMeaningContextId,
                               std::function<void(bool)> finished) {
    QJsonObject body{
        {"meaning_id", nullableId(expression.meaningId)},
        {"new_meaning_title", nullableText(newMeaningTitle)},
        {"new_meaning_context_id", nullableId(newMeaningContextId)},
        {"expression_type_id", expression.expressionTypeId},
        {"part_of_speech_id", nullableId(expression.partOfSpeechId)},
        {"explanation", nullableText(expression.explanation)}
    };
    for (std::size_t index = 0; index < expression.translations.size(); ++index) {
        const auto &translation = expression.translations[index];
        const auto prefix = QString::fromLatin1(expressionLanguages[index].code) + '_';
        body.insert(prefix + "content", nullableText(translation.content));
        body.insert(prefix + "example_sentence", nullableText(translation.exampleSentence));
        body.insert(prefix + "no_direct_translation", translation.noDirectTranslation);
        body.insert(prefix + "usage_goal_id", translation.usageGoalId);
        body.insert(prefix + "is_favorite", translation.isFavorite);
    }
    if (expression.id == 0) {
        sendChange(PATH_EXPRESSIONS, "POST", body, &ApiClient::expressionsChanged, std::move(finished));
    } else {
        sendChange(QString("%1/%2").arg(PATH_EXPRESSIONS).arg(expression.id), "PUT",
                   body, &ApiClient::expressionsChanged, std::move(finished));
    }
}

void ApiClient::updateExpressionMeaning(const int id, const int meaningId) {
    sendChange(QString("%1/%2/meaning").arg(PATH_EXPRESSIONS).arg(id), "PUT",
               {{"meaning_id", nullableId(meaningId)}}, &ApiClient::expressionsChanged);
}

void ApiClient::deleteExpression(const int id) {
    sendChange(QString("%1/%2").arg(PATH_EXPRESSIONS).arg(id), "DELETE", {}, &ApiClient::expressionsChanged);
}

void ApiClient::saveLanguageContext(const int id, const QString &name) {
    if (id == 0) {
        sendChange(PATH_LANGUAGE_CONTEXTS, "POST", {{"name", name}}, &ApiClient::expressionsChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_LANGUAGE_CONTEXTS).arg(id), "PUT",
                   {{"name", name}}, &ApiClient::expressionsChanged);
    }
}

void ApiClient::deleteLanguageContext(const int id) {
    sendChange(QString("%1/%2").arg(PATH_LANGUAGE_CONTEXTS).arg(id), "DELETE", {}, &ApiClient::expressionsChanged);
}

void ApiClient::saveMeaning(const int id, const int contextId, const QString &title) {
    const QJsonObject body{{"context_id", contextId}, {"title", title}};
    if (id == 0) {
        sendChange(PATH_MEANINGS, "POST", body, &ApiClient::expressionsChanged);
    } else {
        sendChange(QString("%1/%2").arg(PATH_MEANINGS).arg(id), "PUT", body, &ApiClient::expressionsChanged);
    }
}

void ApiClient::deleteMeaning(const int id) {
    sendChange(QString("%1/%2").arg(PATH_MEANINGS).arg(id), "DELETE", {}, &ApiClient::expressionsChanged);
}
