#ifndef DESKTOP_PERSON_H
#define DESKTOP_PERSON_H

#include "Comment.h"

#include <QDate>
#include <QString>

inline constexpr int artistCategoryId = 3;

struct PersonSocialAccount {
    int id = 0;
    QString platform;
    QString username;
    QString url;
};

struct Person {
    int id = 0;
    QString firstName;
    QString lastName;
    QString displayName;
    QDate birthDate;
    QDate deathDate;
    QString birthDateText;
    QString deathDateText;
    QString gender;
    QString birthplace;
    QString deathplace;
    QString nationality;
    QString description;
    QString email;
    QString phoneNumber;
    QString residence;
    QString address;
    QString website;
    int categoryId = 0;
    std::vector<PersonSocialAccount> socialAccounts;
    std::vector<Comment> comments;

    QString fullName() const {
        return (firstName.trimmed() + ' ' + lastName.trimmed()).trimmed();
    }

    QString listName() const {
        const QString display = displayName.trimmed();
        if (!display.isEmpty()) {
            return display;
        }
        const QString full = fullName();
        return full.isEmpty() ? QStringLiteral("Unbenannte Person") : full;
    }
};

#endif // DESKTOP_PERSON_H
