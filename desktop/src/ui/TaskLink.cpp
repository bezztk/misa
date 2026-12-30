#include "TaskLink.h"

#include "../api/ApiClient.h"
#include "CalendarEntryDialog.h"
#include "CommentUi.h"
#include "EntityContextMenu.h"
#include "TaskEditDialog.h"
#include "TaskRelationsDialog.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"

#include <QDialog>
#include <QPointer>

#include <algorithm>
#include <memory>
#include <utility>

namespace {
constexpr int taskEntityTypeId = 2;
}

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

void TaskLink::showMenu(QWidget *parent, ApiClient &apiClient, Task selectedTask, const QPoint &position) {
    if (!parent) {
        return;
    }
    const auto task = std::make_shared<const Task>(std::move(selectedTask));
    const int id = task->id;
    const QString planningLabel = task->routine
        ? (task->routine->scheduledAt.isValid() ? "Termin anzeigen oder ändern" : "Termin einplanen")
        : "Zeitplanung anzeigen";
    EntityContextMenu::Actions actions{
        .edit = [parent, &apiClient, task] { showTaskEditDialog(parent, apiClient, *task); },
        .extra = {
            {Icons::get(Icons::Checklist), "Aufgabe öffnen", [parent, &apiClient, id] {
                openTask(parent, apiClient, id);
            }},
            {Icons::get(Icons::Calendar), planningLabel, [parent, &apiClient, task] {
                showTaskPlanningDialog(parent, apiClient, *task);
            }}
        }
    };
    if (!task->routine) {
        const auto schedule = [parent, &apiClient, task](const bool reminder) {
            if (const auto entry = showTaskScheduleDialog(parent, *task, reminder)) {
                apiClient.createCalendarEntry(*entry);
            }
        };
        actions.extra.push_back({
            .icon = Icons::get(Icons::Clock),
            .label = "Einplanen",
            .children = {
                {{}, "Erinnerung", [schedule] { schedule(true); }},
                {{}, "Termin", [schedule] { schedule(false); }}
            }
        });
        actions.remove = [&apiClient, id] { apiClient.deleteTask(id); };
    } else if (!task->routine->systemTypeKey.isEmpty()) {
        actions.extra.push_back({
            {}, task->routine->workoutPlanId ? "Trainingsplan öffnen" : "Verknüpfte Funktion öffnen",
            [owner = QPointer<QWidget>(parent), &apiClient, task] {
                emit apiClient.routineFeatureRequested(task->routine->systemTypeKey, task->routine->workoutPlanId);
                if (auto *dialog = qobject_cast<QDialog *>(owner.data())) {
                    dialog->accept();
                }
            }
        });
    }
    actions.extra.push_back({Icons::get(Icons::Link), "Beziehungen verwalten", [parent, &apiClient, id, task] {
        showRelationsDialog(parent, apiClient, RelationSource::Task, id, task->name);
    }});
    actions.extra.push_back({Icons::get(Icons::Comments), "Kommentare", [parent, &apiClient, task] {
        showComments(parent, apiClient, *task);
    }});
    actions.extra.push_back({Icons::get(Icons::VersionHistory), "Versionshistorie", [parent, &apiClient, id, task] {
        showVersionHistoryDialog(parent, apiClient, id, "Versionshistorie – " + task->name);
    }});
    EntityContextMenu::popup(*parent, apiClient, taskEntityTypeId, id, position, std::move(actions));
}
