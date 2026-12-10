#include "TaskLink.h"

#include "../api/ApiClient.h"
#include "CalendarEntryDialog.h"
#include "CommentUi.h"
#include "TaskEditDialog.h"
#include "TaskRelationsDialog.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"

#include <QDialog>
#include <QMenu>
#include <QPointer>

#include <algorithm>
#include <utility>

TaskLink::TaskLink(ApiClient &apiClient, const Task &task, QWidget *parent, const Presentation presentation)
    : TaskLink(apiClient, task.id, task.name, parent, presentation) {
    connect(this, &EntryLink::menuRequested, this, [this, &apiClient, task](const QPoint &position) {
        showMenu(window(), apiClient, task, position);
    });
}

TaskLink::TaskLink(ApiClient &apiClient, const int id, const QString &name, QWidget *parent)
    : TaskLink(apiClient, id, name, parent, Presentation::Compact) {
    connect(this, &EntryLink::menuRequested, this, [this, &apiClient, id](const QPoint &position) {
        apiClient.getTasks(*this, [this, &apiClient, id, position](auto tasks) {
            if (tasks) {
                const auto task = std::ranges::find(*tasks, id, &Task::id);
                if (task != tasks->end()) {
                    showMenu(window(), apiClient, *task, position);
                }
            }
        });
    });
}

TaskLink::TaskLink(ApiClient &apiClient, const int id, const QString &name, QWidget *parent,
                   const Presentation presentation)
    : EntryLink(Icons::get(Icons::Checklist), name, presentation, parent) {
    connect(this, &QPushButton::clicked, this, [this, &apiClient, id] {
        openTask(this, apiClient, id);
    });
}

void TaskLink::openTask(QWidget *source, ApiClient &apiClient, const int id) {
    closeParentDialogs(source);
    emit apiClient.taskOpenRequested(id);
}

void TaskLink::showComments(QWidget *parent, ApiClient &apiClient, Task task) {
    showCommentsDialog(parent, apiClient, task.id, "Kommentare – " + task.name, task.comments);
    apiClient.getTasks();
}

void TaskLink::showMenu(QWidget *parent, ApiClient &apiClient, Task task, const QPoint &position) {
    const QPointer<QWidget> owner(parent);
    QMenu menu;
    const auto *open = menu.addAction(Icons::get(Icons::Checklist), "Aufgabe öffnen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *planning = menu.addAction(Icons::get(Icons::Calendar), task.routine
        ? (task.routine->scheduledAt.isValid() ? "Termin anzeigen oder ändern" : "Termin einplanen")
        : "Zeitplanung anzeigen");
    QAction *reminder = nullptr;
    QAction *appointment = nullptr;
    if (!task.routine) {
        auto *schedule = menu.addMenu(Icons::get(Icons::Clock), "Einplanen");
        reminder = schedule->addAction("Erinnerung");
        appointment = schedule->addAction("Termin");
    }
    QAction *feature = nullptr;
    if (task.routine && !task.routine->systemTypeKey.isEmpty()) {
        feature = menu.addAction(task.routine->workoutPlanId ? "Trainingsplan öffnen" : "Verknüpfte Funktion öffnen");
    }
    const auto *relations = menu.addAction(Icons::get(Icons::Link), "Beziehungen verwalten");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");
    QAction *remove = nullptr;
    if (!task.routine) {
        menu.addSeparator();
        remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    }

    const auto *selected = menu.exec(position);
    if (!selected || !owner) {
        return;
    }
    if (selected == open) {
        openTask(owner, apiClient, task.id);
    } else if (selected == edit) {
        showTaskEditDialog(owner, apiClient, task);
    } else if (selected == reminder || selected == appointment) {
        if (const auto entry = showTaskScheduleDialog(owner, task, selected == reminder)) {
            apiClient.createCalendarEntry(*entry);
        }
    } else if (selected == planning) {
        showTaskPlanningDialog(owner, apiClient, task);
    } else if (selected == feature) {
        emit apiClient.routineFeatureRequested(task.routine->systemTypeKey, task.routine->workoutPlanId);
        if (auto *dialog = qobject_cast<QDialog *>(owner.data())) {
            dialog->accept();
        }
    } else if (selected == relations) {
        showRelationsDialog(owner, apiClient, RelationSource::Task, task.id, task.name);
    } else if (selected == comments) {
        showComments(owner, apiClient, std::move(task));
    } else if (selected == history) {
        showVersionHistoryDialog(owner, apiClient, task.id, "Versionshistorie – " + task.name);
    } else if (selected == remove) {
        apiClient.deleteTask(task.id);
    }
}
