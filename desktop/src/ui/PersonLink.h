#ifndef DESKTOP_PERSONLINK_H
#define DESKTOP_PERSONLINK_H

#include "EntryLink.h"

class ApiClient;

class PersonLink final : public EntryLink {
public:
    PersonLink(ApiClient &apiClient, int id, const QString &name, QWidget *parent);
};

#endif // DESKTOP_PERSONLINK_H
