#include "RoutineView.h"
#include "WorkspaceManager.h"
#include "resources/Icons.h"

#include "CommentUi.h"
#include "CalendarEntryDialog.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "RoutineDialog.h"
#include "Theme.h"
#include "TaskEditDialog.h"
#include "TaskView.h"
#include "UiLocale.h"
#include "VersionHistoryDialog.h"
#include "../api/ApiClient.h"

#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTimeZone>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int routineDetailsRole = Qt::UserRole;
constexpr int routinePastCountRole = Qt::UserRole + 1;

class RoutineListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 56};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);

        const int padding = Theme::metric("spaceXl");
        const QRect bounds = option.rect.adjusted(padding, 0, -padding, 0);
        const QString count = index.data(routinePastCountRole).toString();
        QFont font = option.font;
        font.setPixelSize(Theme::metric("fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        const QFontMetrics titleMetrics(font);
        const int countWidth = titleMetrics.horizontalAdvance(count);
        painter->drawText(bounds, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, count);

        const int textWidth = qMax(0, bounds.width() - countWidth - Theme::metric("spaceLg"));
        QFont detailFont = option.font;
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics detailMetrics(detailFont);
        const int gap = Theme::metric("spaceXs");
        const int top = bounds.y() + (bounds.height() - titleMetrics.height() - detailMetrics.height() - gap) / 2;
        const QRect titleRect(bounds.x(), top, textWidth, titleMetrics.height());
        const QRect detailsRect(bounds.x(), top + titleMetrics.height() + gap, textWidth, detailMetrics.height());
        const int textFlags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
        painter->drawText(titleRect, textFlags,
            titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, textWidth));
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(detailsRect, textFlags,
            detailMetrics.elidedText(index.data(routineDetailsRole).toString(), Qt::ElideRight, textWidth));
        if (index.row() + 1 < index.model()->rowCount()) {
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
        }
        painter->restore();
    }
};

} // namespace

RoutineView::RoutineView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), list(new QListWidget(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    list->setAccessibleName("Routinen");
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setItemDelegate(new RoutineListDelegate(list));
    layout->addWidget(list);

    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        showRoutineDetail(this, apiClient, routines[list->row(item)]);
    });
    connect(list, &QListWidget::customContextMenuRequested, this, &RoutineView::showRoutineMenu);
    connect(&apiClient, &ApiClient::routinesReceived, this, [this](const std::vector<Routine> &received) {
        routines = received;
        list->clear();
        for (const auto &routine : routines) {
            const QString type = routine.settings.flexiblePeriod.isEmpty() ? "Fest" : "Flexibel";
            const QString next = routine.nextScheduledAt.isValid()
                ? "Nächste Ausführung " + germanUiLocale().toString(routine.nextScheduledAt.toLocalTime(), "ddd, dd.MM.yyyy, HH:mm")
                : "Keine geplante Ausführung";
            const QString details = type + " · " + next;
            const QString count = QString::number(routine.pastExecutionCount);
            auto *item = new QListWidgetItem(routine.settings.name, list);
            item->setData(routineDetailsRole, details);
            item->setData(routinePastCountRole, count);
            item->setData(Qt::AccessibleDescriptionRole, details + " · Bisherige Ausführungen " + count);
        }
    });
    connect(&apiClient, &ApiClient::routineCreated, this, [this] { apiClient.getRoutines(); });
    connect(&apiClient, &ApiClient::routinesChanged, this, [this] { apiClient.getRoutines(); });
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, [this] { apiClient.getRoutines(); });
}

void RoutineView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        apiClient.getRoutines();
    }
}

void RoutineView::openCreateDialog(const std::optional<SystemRoutineType> &type) {
    if (const auto settings = showRoutineDialog(this, QDate::currentDate(), type)) {
        apiClient.createRoutine(*settings);
    }
}

void RoutineView::showRoutineMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    Routine routine = routines[list->row(item)];
    const QString &name = routine.settings.name;
    QMenu menu(this);
    const auto *open = menu.addAction(Icons::get(Icons::Routine), "Ausführungen öffnen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");

    const auto *selected = menu.exec(list->viewport()->mapToGlobal(position));
    if (selected == open) {
        showRoutineDetail(this, apiClient, routine);
    } else if (selected == edit) {
        showRoutineEditDialog(this, apiClient, routine);
    } else if (selected == comments) {
        showCommentsDialog(this, apiClient, routine.entityId, "Kommentare – " + name, routine.comments);
        apiClient.getRoutines();
    } else if (selected == history) {
        showVersionHistoryDialog(this, apiClient, routine.entityId, "Versionshistorie – " + name);
    } else if (selected == remove) {
        QMessageBox confirmation(QMessageBox::Warning, "Routine löschen",
            QString("„%1“ mit allen Aufgaben, Terminen und der Ausführungshistorie löschen?").arg(name),
            QMessageBox::NoButton, this);
        auto *confirm = confirmation.addButton("Löschen", QMessageBox::DestructiveRole);
        auto *cancel = confirmation.addButton("Abbrechen", QMessageBox::RejectRole);
        confirmation.setDefaultButton(cancel);
        confirmation.exec();
        if (confirmation.clickedButton() == confirm) {
            apiClient.deleteRoutine(routine.id);
        }
    }
}

namespace {

QTreeWidget *executionTree(QWidget *parent, const QStringList &columns) {
    auto *tree = new QTreeWidget(parent);
    tree->setHeaderLabels(columns);
    tree->setAlternatingRowColors(true);
    tree->setRootIsDecorated(true);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < columns.size(); ++column) {
        tree->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    return tree;
}

QTreeWidgetItem *executionGroup(QTreeWidget &tree, const QString &label) {
    auto *group = new QTreeWidgetItem(&tree, {label});
    group->setFirstColumnSpanned(true);
    group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
    return group;
}

void connectExecutionActions(
    QDialog &dialog, ApiClient &apiClient, QTreeWidget &tree, const std::vector<Task> &tasks,
    const std::function<void(const Task &)> &activate
) {
    const auto getTask = [&tasks](const QTreeWidgetItem *item) -> const Task * {
        if (!item || !item->data(0, Qt::UserRole).isValid()) {
            return nullptr;
        }
        const auto task = std::ranges::find(tasks, item->data(0, Qt::UserRole).toInt(), &Task::id);
        return task != tasks.end() ? &*task : nullptr;
    };
    QObject::connect(&tree, &QTreeWidget::itemActivated, &dialog, [=](QTreeWidgetItem *item) {
        if (const auto *task = getTask(item)) {
            const Task selected = *task;
            activate(selected);
        }
    });
    QObject::connect(&tree, &QTreeWidget::customContextMenuRequested, &dialog,
        [&dialog, &apiClient, &tree, &tasks, getTask](const QPoint &position) {
            if (const auto *task = getTask(tree.itemAt(position))) {
                showTaskActions(&dialog, apiClient, *task, tree.viewport()->mapToGlobal(position),
                    [&dialog, &apiClient, &tasks](const int id) {
                        const auto linked = std::ranges::find(tasks, id, &Task::id);
                        if (linked != tasks.end()) {
                            const Task selected = *linked;
                            showTaskEditDialog(&dialog, apiClient, selected);
                        }
                    });
            }
        });
}

void addExecutionCloseButton(QDialog &dialog, QVBoxLayout &layout) {
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(buttons);
}

} // namespace

void showRoutineDetail(QWidget *parent, ApiClient &apiClient, Routine routine) {
    QDialog dialog(parent);
    dialog.setWindowTitle(routine.settings.name);
    dialog.resize(870, 480);
    auto *layout = new QVBoxLayout(&dialog);
    auto *actions = new QHBoxLayout;
    auto *edit = new QPushButton(Icons::get(Icons::Edit), "Routine bearbeiten", &dialog);
    actions->addWidget(edit);
    if (!routine.settings.systemRoutineTypeKey.isEmpty()) {
        auto *feature = new QPushButton("Verknüpfte Funktion öffnen", &dialog);
        QObject::connect(feature, &QPushButton::clicked, &dialog, [&] {
            emit apiClient.routineFeatureRequested(routine.settings.systemRoutineTypeKey);
            dialog.accept();
        });
        actions->addWidget(feature);
    }
    actions->addStretch();
    layout->addLayout(actions);
    auto *tree = executionTree(&dialog, {"Aufgabe", "Zeitraum", "Termin", "Status"});
    layout->addWidget(tree, 1);
    addExecutionCloseButton(dialog, *layout);

    std::vector<Task> tasks;
    const auto render = [&] {
        tree->clear();
        const auto now = QDateTime::currentDateTimeUtc();
        auto *current = executionGroup(*tree, "Aktuell");
        auto *future = executionGroup(*tree, "Zukünftig");
        auto *past = executionGroup(*tree, "Vergangen");
        const auto &states = apiClient.metadata().systemTaskStates;
        for (const Task &task : tasks) {
            if (!task.routine || task.routine->routineId != routine.id) {
                continue;
            }
            const auto &execution = *task.routine;
            auto *group = execution.windowEnd <= now ? past : execution.windowStart > now ? future : current;
            const auto state = std::ranges::find(states, task.stateId, &MetadataItem::id);
            const auto status = state == states.end() ? QString() : state->displayName.value_or(state->name);
            auto *row = new QTreeWidgetItem(group, {task.name, routineWindowText(task), routineTaskTimeText(task), status});
            row->setData(0, Qt::UserRole, task.id);
        }
        for (auto *group : {current, future, past}) {
            if (group->childCount() == 0) {
                auto *empty = new QTreeWidgetItem(group, {"Keine Ausführungen"});
                empty->setFirstColumnSpanned(true);
                empty->setFlags(empty->flags() & ~Qt::ItemIsSelectable);
            }
            group->setExpanded(true);
        }
    };
    QObject::connect(edit, &QPushButton::clicked, &dialog, [&] {
        showRoutineEditDialog(&dialog, apiClient, routine);
    });
    QObject::connect(&apiClient, &ApiClient::routinesReceived, &dialog, [&](const std::vector<Routine> &received) {
        const auto updated = std::ranges::find(received, routine.id, &Routine::id);
        if (updated != received.end()) {
            routine = *updated;
            dialog.setWindowTitle(routine.settings.name);
        }
    });
    QObject::connect(&apiClient, &ApiClient::routinesChanged, &dialog, [&] { apiClient.getRoutines(); });
    QObject::connect(&apiClient, &ApiClient::metadataReceived, &dialog, render);
    QObject::connect(&apiClient, &ApiClient::taskReceived, &dialog, [&](const std::vector<Task> &received) {
        tasks = received;
        render();
    });
    connectExecutionActions(dialog, apiClient, *tree, tasks, [&](const Task &task) {
        showTaskEditDialog(&dialog, apiClient, task);
    });
    apiClient.getTasks();
    dialog.exec();
}

void showRoutinePlanner(QWidget *parent, ApiClient &apiClient, const QDate from, const QDate through) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Routinen einplanen");
    dialog.resize(870, 460);
    auto *layout = new QVBoxLayout(&dialog);
    auto *dates = new QHBoxLayout;
    auto *first = new QDateEdit(from, &dialog);
    auto *last = new QDateEdit(through, &dialog);
    last->setMinimumDate(from);
    dates->addWidget(new QLabel("Von", &dialog));
    dates->addWidget(first);
    dates->addWidget(new QLabel("Bis", &dialog));
    dates->addWidget(last);
    for (auto *date : {first, last}) {
        date->setCalendarPopup(true);
        date->setDisplayFormat("dd.MM.yyyy");
    }
    dates->addStretch();
    layout->addLayout(dates);
    auto *tree = executionTree(&dialog, {"Aufgabe", "Dauer", "Gültiger Zeitraum", "Termin"});
    layout->addWidget(tree, 1);
    auto *schedule = new QPushButton("Termin wählen", &dialog);
    schedule->setEnabled(false);
    layout->addWidget(schedule, 0, Qt::AlignLeft);
    addExecutionCloseButton(dialog, *layout);

    std::vector<Task> tasks;
    const QTimeZone zone("Europe/Berlin");
    const auto render = [&] {
        tree->clear();
        const auto start = first->date().startOfDay(zone);
        const auto end = last->date().addDays(1).startOfDay(zone);
        const auto now = QDateTime::currentDateTimeUtc();
        auto *unscheduled = executionGroup(*tree, "Noch nicht verplant");
        auto *scheduled = executionGroup(*tree, "Verplant");
        for (const Task &task : tasks) {
            if (!task.routine || !task.isOpen() || task.routine->windowEnd <= now) {
                continue;
            }
            const auto &execution = *task.routine;
            const bool planned = execution.scheduledAt.isValid();
            if (planned ? (execution.scheduledAt >= end || execution.scheduledAt < start)
                        : (execution.windowStart >= end || execution.windowEnd <= start)) {
                continue;
            }
            const auto duration = task.estimatedEffortMinutes
                ? QString("%1 Minuten").arg(*task.estimatedEffortMinutes) : QStringLiteral("Erinnerung");
            auto *row = new QTreeWidgetItem(planned ? scheduled : unscheduled,
                {task.name, duration, routineWindowText(task), planned ? routineTaskTimeText(task) : QString()});
            row->setData(0, Qt::UserRole, task.id);
        }
        for (auto *group : {unscheduled, scheduled}) {
            if (group->childCount() == 0) {
                auto *empty = new QTreeWidgetItem(group, {"Keine offenen Ausführungen im gewählten Zeitraum"});
                empty->setFirstColumnSpanned(true);
                empty->setFlags(empty->flags() & ~Qt::ItemIsSelectable);
            }
            group->setExpanded(true);
        }
    };
    const auto scheduleTask = [&](const Task &task) {
        showRoutineScheduleDialog(&dialog, apiClient, task, first->date());
    };
    QObject::connect(first, &QDateEdit::dateChanged, &dialog, [&](const QDate date) {
        last->setMinimumDate(date);
        render();
    });
    QObject::connect(last, &QDateEdit::dateChanged, &dialog, render);
    QObject::connect(tree, &QTreeWidget::currentItemChanged, &dialog, [schedule](const QTreeWidgetItem *item) {
        schedule->setEnabled(item && item->data(0, Qt::UserRole).isValid());
    });
    QObject::connect(schedule, &QPushButton::clicked, &dialog, [&] {
        const auto *item = tree->currentItem();
        if (item && item->data(0, Qt::UserRole).isValid()) {
            const auto task = std::ranges::find(tasks, item->data(0, Qt::UserRole).toInt(), &Task::id);
            if (task != tasks.end()) {
                const Task selected = *task;
                scheduleTask(selected);
            }
        }
    });
    QObject::connect(&apiClient, &ApiClient::taskReceived, &dialog, [&](const std::vector<Task> &received) {
        tasks = received;
        render();
    });
    connectExecutionActions(dialog, apiClient, *tree, tasks, scheduleTask);
    apiClient.getTasks();
    dialog.exec();
}
