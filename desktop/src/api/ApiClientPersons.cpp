#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

namespace {
Person personFromJson(const QJsonObject &object) {
    Person person{
        .id = object["entity_id"].toInt(),
        .firstName = object["first_name"].toString(),
        .lastName = object["last_name"].toString(),
        .displayName = object["display_name"].toString(),
        .birthDate = QDate::fromString(object["birth_date"].toString(), Qt::ISODate),
        .deathDate = QDate::fromString(object["death_date"].toString(), Qt::ISODate),
        .birthDateText = object["birth_date_text"].toString(),
        .deathDateText = object["death_date_text"].toString(),
        .gender = object["gender"].toString(),
        .birthplace = object["birthplace"].toString(),
        .deathplace = object["deathplace"].toString(),
        .nationality = object["nationality"].toString(),
        .description = object["description"].toString(),
        .email = object["email"].toString(),
        .phoneNumber = object["phone_number"].toString(),
        .residence = object["residence"].toString(),
        .address = object["address"].toString(),
        .website = object["website"].toString(),
        .tags = {},
        .socialAccounts = {},
        .comments = parseComments(object["comments"].toArray())
    };
    for (const auto &tag : object["tags"].toArray()) {
        person.tags.append(tag.toString());
    }
    for (const QJsonValue &value : object["social_accounts"].toArray()) {
        const auto account = value.toObject();
        person.socialAccounts.push_back({
            .id = account["id"].toInt(),
            .platform = account["platform"].toString(),
            .username = account["username"].toString(),
            .url = account["url"].toString()
        });
    }
    return person;
}

QJsonValue optionalText(const QString &text) {
    return text.trimmed().isEmpty() ? QJsonValue::Null : QJsonValue(text);
}

QJsonValue optionalDate(const QDate &date) {
    return date.isValid() ? QJsonValue(date.toString(Qt::ISODate)) : QJsonValue::Null;
}
}

void ApiClient::getPersons() {
    requestPersons(*this, false, [this](auto persons) {
        if (persons) {
            emit personsReceived(*persons);
        }
    });
}

void ApiClient::getPersons(QObject &context, std::function<void(std::optional<std::vector<Person>>)> finished) {
    requestPersons(context, true, std::move(finished));
}

void ApiClient::requestPersons(QObject &context, const bool handleErrorLocally,
                               std::function<void(std::optional<std::vector<Person>>)> finished) {
    auto *reply = getData(PATH_PERSONS, handleErrorLocally);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        QJsonDocument response;
        if (!readJson(reply, "Personen laden", response) || !response.isArray()) {
            finished(std::nullopt);
            return;
        }
        std::vector<Person> persons;
        for (const QJsonValue &value : response.array()) {
            persons.push_back(personFromJson(value.toObject()));
        }
        finished(std::move(persons));
    });
}

void ApiClient::savePerson(const Person &person, LoadFinished finished) {
    QJsonArray accounts;
    for (const auto &account : person.socialAccounts) {
        QJsonObject entry{
            {"platform", account.platform},
            {"username", optionalText(account.username)},
            {"url", optionalText(account.url)}
        };
        if (account.id != 0) {
            entry.insert("id", account.id);
        }
        accounts.append(entry);
    }

    const QJsonObject body{
        {"first_name", optionalText(person.firstName)},
        {"last_name", optionalText(person.lastName)},
        {"display_name", optionalText(person.displayName)},
        {"birth_date", optionalDate(person.birthDate)},
        {"death_date", optionalDate(person.deathDate)},
        {"birth_date_text", optionalText(person.birthDateText)},
        {"death_date_text", optionalText(person.deathDateText)},
        {"gender", optionalText(person.gender)},
        {"birthplace", optionalText(person.birthplace)},
        {"deathplace", optionalText(person.deathplace)},
        {"nationality", optionalText(person.nationality)},
        {"description", optionalText(person.description)},
        {"email", optionalText(person.email)},
        {"phone_number", optionalText(person.phoneNumber)},
        {"residence", optionalText(person.residence)},
        {"address", optionalText(person.address)},
        {"website", optionalText(person.website)},
        {"social_accounts", accounts}
    };
    if (person.id == 0) {
        sendChange(PATH_PERSONS, "POST", body, &ApiClient::personsChanged, std::move(finished));
    } else {
        sendChange(QString("%1/%2").arg(PATH_PERSONS).arg(person.id), "PUT", body,
                   &ApiClient::personsChanged, std::move(finished));
    }
}

void ApiClient::deletePerson(const int id) {
    sendChange(QString("%1/%2").arg(PATH_PERSONS).arg(id), "DELETE", {}, &ApiClient::personsChanged);
}
