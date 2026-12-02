#include "ApiClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

#include <utility>

void ApiClient::getMusicTitles(QObject &context, std::function<void(const QStringList &)> received) {
    auto *reply = getData(PATH_MUSIC, false);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, received = std::move(received)] {
        QJsonDocument response;
        if (!readJson(reply, "Musiktitel laden", response)) {
            return;
        }
        if (!response.isArray()) {
            emit requestFailed("Musiktitel laden: Unerwartetes Datenformat");
            return;
        }

        QStringList titles;
        for (const auto &value : response.array()) {
            titles.append(value.toString());
        }
        received(titles);
    });
}

void ApiClient::importMusic(const QString &url, QObject &context,
                            std::function<void(const QString &)> finished) {
    QNetworkRequest request(buildUrl(QString(PATH_MUSIC) + "/import"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(HANDLE_ERROR_LOCALLY, true);
    auto *reply = manager.post(request, QJsonDocument(QJsonObject{{"url", url}}).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &context, [this, reply, finished = std::move(finished)] {
        if (requestSucceeded(reply)) {
            emit musicChanged();
            finished({});
            return;
        }

        switch (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()) {
            case 400:
                finished("Der YouTube-Link ist ungültig.");
                break;
            case 409:
                finished("Dieser Titel wurde bereits importiert.");
                break;
            case 502:
                finished("Der Titel konnte nicht von YouTube heruntergeladen werden.");
                break;
            default:
                finished("Der Titel konnte nicht importiert werden.");
                break;
        }
    });
}
