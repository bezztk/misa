#include "PersonLink.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "resources/Icons.h"

PersonLink::PersonLink(ApiClient &apiClient, const int id, const QString &name, QWidget *parent)
    : EntryLink(Icons::get(Icons::Person), name, Presentation::Chip, parent) {
    setStyleSheet(styleSheet() + Theme::style(R"(
        QPushButton[entryLinkChip="true"] {
            color: ${textPrimary};
            text-decoration: underline;
        }
    )"));
    auto labelFont = font();
    labelFont.setPixelSize(Theme::metric("fontCaption"));
    setFont(labelFont);
    connect(this, &QPushButton::clicked, this, [this, &apiClient, id] {
        closeParentDialogs(this);
        emit apiClient.personOpenRequested(id);
    });
}
