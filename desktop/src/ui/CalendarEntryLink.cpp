#include "CalendarEntryLink.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "resources/Icons.h"

CalendarEntryLink::CalendarEntryLink(ApiClient &apiClient, QWidget *parent)
    : EntryLink(Icons::get(Icons::Clock), {}, Presentation::Compact, parent) {
    static const QString tagStyle = Theme::style(R"(
        QPushButton {
            padding: 0 ${spaceXs}px;
            background: ${surfaceInput};
            color: ${accent};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusMd}px;
            text-align: left;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:pressed { background: ${statePressed}; }
        QPushButton:focus { border-color: ${borderFocus}; }
    )");
    setStyleSheet(tagStyle);
    connect(this, &QPushButton::clicked, this, [this, &apiClient] {
        const int id = entryId;
        closeParentDialogs(this);
        emit apiClient.calendarEntryOpenRequested(id);
    });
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
