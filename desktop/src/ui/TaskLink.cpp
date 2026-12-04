#include "TaskLink.h"

#include "../api/ApiClient.h"
#include "CalendarEntryDialog.h"
#include "CommentUi.h"
#include "TaskEditDialog.h"
#include "TaskRelationsDialog.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"

#include <QContextMenuEvent>
#include <QDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPointer>
#include <QStyleOptionButton>
#include <QStylePainter>

#include <utility>

TaskLink::TaskLink(ApiClient &apiClient, const Task &task, QWidget *parent)
    : QPushButton(Icons::get(Icons::Checklist), QString(task.name).replace('&', "&&"), parent),
      apiClient(apiClient), task(task) {
    setAccessibleName(task.name);
    setToolTip(QStringLiteral("<qt>%1</qt>").arg(task.name.toHtmlEscaped()));
    setIconSize(Theme::iconSize("iconTiny"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAutoDefault(false);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    static const QString linkStyle = Theme::style(R"(
        QPushButton {
            padding: 0 ${spaceXs}px;
            background: transparent;
            color: ${accent};
            border: ${borderWidth}px solid transparent;
            text-align: left;
            text-decoration: underline;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:pressed { background: ${statePressed}; }
        QPushButton:focus { border-color: ${borderFocus}; }
        QPushButton#contextTask, QPushButton#contextNestedTask {
            padding: 0 ${spaceSm}px;
            font-size: ${fontBody}px;
        }
        QPushButton#contextNestedTask { padding-left: 48px; }
    )");
    setStyleSheet(linkStyle);
    connect(this, &QPushButton::clicked, this, [this] {
        openTask(this, this->apiClient, this->task.id);
    });
}

QSize TaskLink::minimumSizeHint() const {
    const int border = Theme::metric("borderWidth");
    const int inset = Theme::metric("spaceXs");
    return {iconSize().width() + 2 * (inset + border),
            qMax(fontMetrics().height(), iconSize().height()) + 2 * border};
}

QSize TaskLink::sizeHint() const {
    QSize size = minimumSizeHint();
    size.rwidth() += Theme::metric("spaceXs") + fontMetrics().horizontalAdvance(task.name);
    return size;
}

void TaskLink::paintEvent(QPaintEvent *) {
    QStyleOptionButton option;
    initStyleOption(&option);
    const QRect content = style()->subElementRect(QStyle::SE_PushButtonContents, &option, this);
    const int width = qMax(0, content.width() - option.iconSize.width() - Theme::metric("spaceXs"));
    option.text = option.fontMetrics.elidedText(option.text, Qt::ElideRight, width, Qt::TextShowMnemonic);
    QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
}

void TaskLink::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        event->accept();
        if (!event->isAutoRepeat()) {
            click();
        }
        return;
    }
    QPushButton::keyPressEvent(event);
}

void TaskLink::contextMenuEvent(QContextMenuEvent *event) {
    event->accept();
    const QPoint position = event->reason() == QContextMenuEvent::Keyboard
        ? mapToGlobal(QPoint(0, height())) : event->globalPos();
    showMenu(window(), apiClient, task, position);
}

void TaskLink::openTask(QWidget *source, ApiClient &apiClient, const int id) {
    QPointer<QWidget> window = source->window();
    while (auto *dialog = qobject_cast<QDialog *>(window.data())) {
        auto *parent = dialog->parentWidget();
        window = parent ? parent->window() : nullptr;
        dialog->accept();
    }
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
        feature = menu.addAction("Verknüpfte Funktion öffnen");
    }
    const auto *relations = menu.addAction("Beziehungen verwalten");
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
        emit apiClient.routineFeatureRequested(task.routine->systemTypeKey);
        if (auto *dialog = qobject_cast<QDialog *>(owner.data())) {
            dialog->accept();
        }
    } else if (selected == relations) {
        showTaskRelationsDialog(owner, apiClient, task.id, task.name);
    } else if (selected == comments) {
        showComments(owner, apiClient, std::move(task));
    } else if (selected == history) {
        showVersionHistoryDialog(owner, apiClient, task.id, "Versionshistorie – " + task.name);
    } else if (selected == remove) {
        apiClient.deleteTask(task.id);
    }
}
