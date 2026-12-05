#include "IdeaLink.h"

#include "../api/ApiClient.h"
#include "CommentUi.h"
#include "IdeaEditDialog.h"
#include "resources/Icons.h"

#include <QMenu>
#include <QPointer>

#include <utility>

namespace {

void openIdea(QWidget *source, ApiClient &apiClient, const int id) {
    EntryLink::closeParentDialogs(source);
    emit apiClient.ideaOpenRequested(id);
}

void showIdeaMenu(QWidget *parent, ApiClient &apiClient, Idea idea, const QPoint &position) {
    const QPointer<QWidget> owner(parent);
    QMenu menu;
    const auto *open = menu.addAction(Icons::get(Icons::Thoughts), "Idee öffnen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare anzeigen");

    const auto *selected = menu.exec(position);
    if (!selected || !owner) {
        return;
    }
    if (selected == open) {
        openIdea(owner, apiClient, idea.id);
    } else if (selected == edit) {
        showIdeaEditDialog(owner, apiClient, std::move(idea));
    } else if (selected == comments) {
        showCommentsDialog(owner, apiClient, idea.id, "Kommentare – " + idea.title, idea.comments);
    }
}

}

IdeaLink::IdeaLink(ApiClient &apiClient, const Idea &idea, QWidget *parent)
    : IdeaLink(apiClient, idea.id, idea.title, parent, Presentation::Row) {
    connect(this, &EntryLink::menuRequested, this, [this, &apiClient, idea](const QPoint &position) {
        showIdeaMenu(window(), apiClient, idea, position);
    });
}

IdeaLink::IdeaLink(ApiClient &apiClient, const int id, const QString &title, QWidget *parent,
                   const Presentation presentation)
    : EntryLink(Icons::get(Icons::Thoughts), title, presentation, parent) {
    connect(this, &QPushButton::clicked, this, [this, &apiClient, id] {
        openIdea(this, apiClient, id);
    });
}
