#ifndef DESKTOP_CALENDARENTRYLINK_H
#define DESKTOP_CALENDARENTRYLINK_H

#include "EntryLink.h"

class ApiClient;
struct CalendarEntry;

class CalendarEntryLink final : public EntryLink {
public:
    CalendarEntryLink(ApiClient &apiClient, QWidget *parent);
    CalendarEntryLink(ApiClient &apiClient, int id, const QString &label, QWidget *parent);
    void setEntry(const CalendarEntry &entry, const QString &label);

private:
    int entryId = 0;
};

#endif // DESKTOP_CALENDARENTRYLINK_H
