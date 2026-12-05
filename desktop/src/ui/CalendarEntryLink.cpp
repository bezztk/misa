#include "CalendarEntryLink.h"

#include "../api/ApiClient.h"
#include "resources/Icons.h"

CalendarEntryLink::CalendarEntryLink(ApiClient &apiClient, QWidget *parent)
    : EntryLink(Icons::get(Icons::Clock), {}, Presentation::Chip, parent) {
    connect(this, &QPushButton::clicked, this, [this, &apiClient] {
        const int id = entryId;
        closeParentDialogs(this);
        emit apiClient.calendarEntryOpenRequested(id);
    });
}

CalendarEntryLink::CalendarEntryLink(ApiClient &apiClient, const int id, const QString &label, QWidget *parent)
    : CalendarEntryLink(apiClient, parent) {
    entryId = id;
    setLinkTitle(label);
}

void CalendarEntryLink::setEntry(const CalendarEntry &entry, const QString &label) {
    entryId = entry.id;
    const auto dateFormat = "dd.MM.yyyy, HH:mm 'Uhr'";
    QString dates = entry.startAt.toLocalTime().toString(dateFormat);
    if (entry.endAt) {
        dates += " – " + entry.endAt->toLocalTime().toString(dateFormat);
    }
    if (accessibleName() != label) {
        setLinkTitle(label);
    }
    setAccessibleDescription(dates);
    setToolTip(QStringLiteral("<qt>%1<br>%2</qt>")
        .arg(entry.name.toHtmlEscaped(), dates.toHtmlEscaped()));
}
