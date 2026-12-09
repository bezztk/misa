#pragma once

#include <QString>

struct Artwork {
    QString title;
    QString description;
    QString creationDate;
    QString location;
    QString collection;
    QString type;
    QString medium;
    QString sourceUrl;
    QString imageRights;
    int personId = 0;
};
