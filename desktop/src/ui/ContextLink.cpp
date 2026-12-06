#include "ContextLink.h"

#include "../api/ApiClient.h"
#include "EntryLink.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QHBoxLayout>
#include <QLabel>

ContextLink::ContextLink(ApiClient &apiClient, const Context &context, QWidget *parent, const bool showCategoryIcon)
    : QWidget(parent) {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    if (showCategoryIcon) {
        auto *icon = new QLabel(this);
        icon->setPixmap(Icons::get(Icons::Category).pixmap(Theme::iconSize("iconTiny"), icon->devicePixelRatioF()));
        layout->addWidget(icon, 0, Qt::AlignVCenter);
    }

    auto *link = new EntryLink(contextIcon(context.icon), context.title, EntryLink::Presentation::Compact, this);
    if (link->icon().isNull()) {
        link->setIconSize(QSize(0, 0));
    }
    layout->addWidget(link);
    connect(link, &QPushButton::clicked, this, [&apiClient, id = context.id] {
        emit apiClient.contextOpenRequested(id);
    });
}
