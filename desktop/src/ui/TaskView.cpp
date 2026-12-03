#include "TaskView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CalendarEntryDialog.h"
#include "CommentUi.h"
#include "ContextMenuStyle.h"
#include "ListUi.h"
#include "RoutineView.h"
#include "TaskEditDialog.h"
#include "TaskPriority.h"
#include "TaskRelationsDialog.h"
#include "VersionHistoryDialog.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

Q_DECLARE_METATYPE(std::vector<TaskRelation>)

namespace {
constexpr int ALL_TASKS = -1;
constexpr int WITHOUT_CONTEXT = 0;
constexpr int ALL_FILTER_VALUES = 0;
constexpr int TASK_IMPORTANT_ROLE = Qt::UserRole + 1;
constexpr int TASK_STATUS_ROLE = Qt::UserRole + 2;
constexpr int TASK_STATUS_COLOR_ROLE = Qt::UserRole + 3;
constexpr int TASK_COMMENT_COUNT_ROLE = Qt::UserRole + 4;
constexpr int TASK_PLANNING_COUNT_ROLE = Qt::UserRole + 5;
constexpr int TASK_DETAILS_ROLE = Qt::UserRole + 6;
constexpr int TASK_RELATIONS_ROLE = Qt::UserRole + 7;
constexpr int routineHeaderRole = Qt::UserRole + 8;
constexpr int routineChildRole = Qt::UserRole + 9;


constexpr int taskLineHeight = 22;
constexpr int priorityDotSize = 7;
constexpr int priorityWidth = priorityDotSize + 9;
constexpr int indicatorIconSize = 14;
constexpr int indicatorIconGap = 4;
constexpr int indicatorGap = 10;

struct TaskCardLine {
    TaskCardLine(const QStyleOptionViewItem &option, const QModelIndex &index)
        : titleFont(option.font), detailFont(option.font),
          details(index.data(TASK_DETAILS_ROLE).toStringList()),
          relations(index.data(TASK_RELATIONS_ROLE).value<std::vector<TaskRelation>>()),
          status(index.data(TASK_STATUS_ROLE).toString()) {
        titleFont.setPixelSize(Theme::metric("fontBody"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics titleMetrics(titleFont);
        const QFontMetrics detailMetrics(detailFont);

        const int lineTop = option.rect.top() + (details.isEmpty() && relations.empty()
            ? (option.rect.height() - taskLineHeight) / 2 : 12);
        const int indent = index.data(routineChildRole).toBool() ? 28 : 0;
        const int iconSpace = index.data(routineHeaderRole).toBool() ? 24 : 0;
        bounds = QRect(option.rect.left() + 24 + indent + iconSpace, lineTop,
            qMax(0, option.rect.width() - 48 - indent - iconSpace), taskLineHeight);
        const int statusWidth = qMin(detailMetrics.horizontalAdvance(status), bounds.width());
        statusRect = QRect(bounds.right() + 1 - statusWidth, lineTop, statusWidth, taskLineHeight);
        const int titleRight = status.isEmpty() ? bounds.right() + 1 : statusRect.left() - 16;
        const int titleLeft = bounds.left() + priorityWidth;
        content = QRect(titleLeft, lineTop, qMax(0, titleRight - titleLeft), taskLineHeight);

        const auto indicatorWidth = [&detailMetrics, &index](const int role) {
            const QString count = index.data(role).toString();
            return count.isEmpty() ? 0 : indicatorIconSize + indicatorIconGap + detailMetrics.horizontalAdvance(count);
        };
        const int commentWidth = indicatorWidth(TASK_COMMENT_COUNT_ROLE);
        const int planningWidth = indicatorWidth(TASK_PLANNING_COUNT_ROLE);
        const int indicatorsWidth = commentWidth + planningWidth
            + (commentWidth > 0 ? indicatorGap : 0) + (planningWidth > 0 ? indicatorGap : 0);
        const int titleWidth = qMax(0, content.width() - indicatorsWidth);
        title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, titleWidth);
        titleRect = QRect(titleLeft, lineTop, titleWidth, taskLineHeight);
        indicatorsLeft = titleLeft + titleMetrics.horizontalAdvance(title);
        commentRect = QRect(indicatorsLeft + indicatorGap, lineTop, commentWidth, taskLineHeight).intersected(content);
        const int planningLeft = indicatorsLeft + indicatorGap + (commentWidth > 0 ? indicatorGap + commentWidth : 0);
        planningRect = QRect(planningLeft, lineTop, planningWidth, taskLineHeight).intersected(content);
    }

    QRect relationRect(const int row) const {
        return bounds.adjusted(priorityWidth, 0, 0, 0)
            .translated(0, (1 + static_cast<int>(details.size()) + row) * taskLineHeight);
    }

    QFont titleFont;
    QFont detailFont;
    QStringList details;
    std::vector<TaskRelation> relations;
    QString status;
    QString title;
    QRect bounds;
    QRect content;
    QRect statusRect;
    QRect titleRect;
    QRect commentRect;
    QRect planningRect;
    int indicatorsLeft;
};

class CardRelationText {
public:
    CardRelationText(const TaskRelation &relation, const QFont &font, const QPalette &palette, const QRect &bounds)
        : bounds(bounds) {
        const QString sentence = taskRelationSentenceTemplate(relation.type);
        const qsizetype placeholder = sentence.indexOf("%1");
        if (placeholder < 0 || bounds.isEmpty()) {
            return;
        }

        const QString suffix = sentence.mid(placeholder + 2);
        const QFontMetrics metrics(font);
        QFont linkFont = font;
        linkFont.setBold(true);
        linkFont.setUnderline(true);
        const QFontMetrics linkMetrics(linkFont);
        const int linkWidth = qMin(linkMetrics.horizontalAdvance(relation.relatedTaskName), bounds.width() / 4);
        const QString prefix = metrics.elidedText(sentence.left(placeholder), Qt::ElideRight, bounds.width() - linkWidth);
        const int available = bounds.width() - metrics.horizontalAdvance(prefix) - metrics.horizontalAdvance(suffix);
        const QString name = linkMetrics.elidedText(relation.relatedTaskName, Qt::ElideRight, qMax(linkWidth, available));
        linkStart = static_cast<int>(prefix.size());
        linkLength = static_cast<int>(name.size());

        layout.setText(prefix + name + suffix);
        layout.setFont(font);
        QTextOption options;
        options.setWrapMode(QTextOption::NoWrap);
        layout.setTextOption(options);
        QTextCharFormat format;
        format.setFont(linkFont);
        format.setForeground(palette.link());
        layout.setFormats({QTextLayout::FormatRange{linkStart, linkLength, format}});
        layout.beginLayout();
        line = layout.createLine();
        if (line.isValid()) {
            line.setLineWidth(bounds.width());
        }
        layout.endLayout();
    }

    void paint(QPainter &painter) const {
        if (line.isValid()) {
            const QPointF origin(bounds.left(), bounds.top() + (bounds.height() - line.height()) / 2);
            layout.draw(&painter, origin);
        }
    }

    bool linkContains(const QPoint &point) const {
        if (!bounds.contains(point) || !line.isValid() || linkLength == 0) {
            return false;
        }
        const int x = point.x() - bounds.left();
        if (x >= line.naturalTextWidth()) {
            return false;
        }
        const int character = line.xToCursor(x, QTextLine::CursorOnCharacter);
        return character >= linkStart && character < linkStart + linkLength;
    }

private:
    QRect bounds;
    QTextLayout layout;
    QTextLine line;
    int linkStart = 0;
    int linkLength = 0;
};

class TaskCardDelegate final : public QStyledItemDelegate {
public:
    TaskCardDelegate(
        std::function<void(int)> openComments, std::function<void(int)> openPlanning,
        std::function<void(int)> openTask, QObject *parent
    ) : QStyledItemDelegate(parent), openComments(std::move(openComments)),
        openPlanning(std::move(openPlanning)), openTask(std::move(openTask)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        const int detailCount = static_cast<int>(index.data(TASK_DETAILS_ROLE).toStringList().size());
        const int relationCount = static_cast<int>(index.data(TASK_RELATIONS_ROLE).value<std::vector<TaskRelation>>().size());
        return {0, qMax(56, 28 + (1 + detailCount + relationCount) * taskLineHeight)};
    }

    void paint(
        QPainter *painter,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) const override {
        painter->save();
        painter->setClipRect(option.rect);

        paintListItemState(*painter, option.rect, option, false);

        const QColor textColor = option.palette.text().color();
        const QColor detailColor = Theme::color("textSecondary");
        const TaskCardLine line(option, index);
        if (index.data(routineHeaderRole).toBool()) {
            Icons::get(Icons::Routine).paint(painter, QRect(line.bounds.left() - 24, line.bounds.top() + 2, 18, 18));
        }
        const QFontMetrics detailMetrics(line.detailFont);
        if (!line.status.isEmpty()) {
            painter->setFont(line.detailFont);
            painter->setPen(index.data(TASK_STATUS_COLOR_ROLE).value<QColor>());
            painter->drawText(line.statusRect,
                Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(line.status, Qt::ElideRight, line.statusRect.width()));
        }

        if (index.data(TASK_IMPORTANT_ROLE).toBool()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::color("taskPriority"));
            painter->drawEllipse(QRect(line.bounds.left(), line.bounds.top() + (taskLineHeight - priorityDotSize) / 2,
                priorityDotSize, priorityDotSize));
            painter->restore();
        }

        painter->save();
        painter->setClipRect(line.content, Qt::IntersectClip);
        painter->setFont(line.titleFont);
        painter->setPen(textColor);
        painter->drawText(line.titleRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, line.title);

        struct Indicator {
            const QIcon &icon;
            QString text;
        };
        const std::array indicators{
            Indicator{commentIcon, index.data(TASK_COMMENT_COUNT_ROLE).toString()},
            Indicator{planningIcon, index.data(TASK_PLANNING_COUNT_ROLE).toString()}
        };
        const int y = line.bounds.top();
        int x = line.indicatorsLeft;
        painter->setFont(line.detailFont);
        painter->setPen(detailColor);
        for (const auto &indicator : indicators) {
            if (!indicator.text.isEmpty()) {
                x += indicatorGap;
                indicator.icon.paint(painter, QRect(x, y + (taskLineHeight - indicatorIconSize) / 2,
                    indicatorIconSize, indicatorIconSize));
                x += indicatorIconSize + indicatorIconGap;
                const int width = detailMetrics.horizontalAdvance(indicator.text);
                painter->drawText(QRect(x, y, width, taskLineHeight),
                    Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, indicator.text);
                x += width;
            }
        }
        painter->restore();

        painter->setFont(line.detailFont);
        painter->setPen(detailColor);
        QRect detailLine = line.bounds.adjusted(priorityWidth, 0, 0, 0);
        for (const QString &detail : line.details) {
            detailLine.translate(0, taskLineHeight);
            painter->drawText(detailLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(detail, Qt::ElideRight, detailLine.width()));
        }
        for (int row = 0; row < static_cast<int>(line.relations.size()); ++row) {
            const QRect bounds = line.relationRect(row);
            painter->save();
            painter->setClipRect(bounds, Qt::IntersectClip);
            CardRelationText(line.relations[row], line.detailFont, option.palette, bounds).paint(*painter);
            painter->restore();
        }

        if (index.row() + 1 < index.model()->rowCount()) {
            const int bottom = option.rect.bottom();
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(option.rect.left(), bottom, option.rect.right(), bottom);
        }
        painter->restore();
    }

    bool editorEvent(
        QEvent *event,
        QAbstractItemModel *model,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) override {
        const auto type = event->type();
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease
            && type != QEvent::MouseButtonDblClick) {
            return QStyledItemDelegate::editorEvent(event, model, option, index);
        }
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) {
            return false;
        }
        const TaskCardLine line(option, index);
        const auto point = mouse->position().toPoint();
        const bool planning = line.planningRect.contains(point);
        const TaskRelation *relation = nullptr;
        const int relationTop = line.relationRect(0).top();
        if (point.y() >= relationTop) {
            const int row = (point.y() - relationTop) / taskLineHeight;
            if (row < static_cast<int>(line.relations.size())
                && CardRelationText(line.relations[row], line.detailFont, option.palette, line.relationRect(row))
                    .linkContains(point)) {
                relation = &line.relations[row];
            }
        }
        const bool hit = relation || planning || line.commentRect.contains(point);
        const int relationId = relation ? relation->id : 0;
        if (type == QEvent::MouseButtonRelease) {
            const bool clicked = hit && pressedItem == index && pressedPlanning == planning
                && pressedRelationId == relationId;
            pressedItem = QModelIndex{};
            if (clicked) {
                if (relation) {
                    openTask(relation->relatedTaskId);
                } else {
                    (planning ? openPlanning : openComments)(index.data(Qt::UserRole).toInt());
                }
            }
        } else {
            pressedItem = hit ? index : QModelIndex{};
            pressedPlanning = planning;
            pressedRelationId = relationId;
        }
        return hit;
    }

private:
    std::function<void(int)> openComments;
    std::function<void(int)> openPlanning;
    std::function<void(int)> openTask;
    QPersistentModelIndex pressedItem;
    bool pressedPlanning = false;
    int pressedRelationId = 0;
    const QIcon commentIcon = Icons::get(Icons::Comments);
    const QIcon planningIcon = Icons::get(Icons::Clock);
};

QColor taskStatusColor(const QString &name) {
    if (name == "in_progress") return Theme::color("statusInProgress");
    if (name == "completed") return Theme::color("statusCompleted");
    if (name == "cancelled" || name == "expired") return Theme::color("statusCancelled");
    return {};
}
}

TaskView::TaskView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    layout->addLayout(toolbar);
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    search = addSearchField(*toolbar, "Aufgaben suchen");
    contextFilter = addFilterComboBox(*toolbar, "Kontext");
    statusFilter = addFilterComboBox(*toolbar, "Status");
    priorityFilter = addFilterComboBox(*toolbar, "Priorität");

    taskCount = new QLabel(this);
    taskCount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    taskCount->setContentsMargins(horizontal, 0, horizontal, 0);
    taskCount->setForegroundRole(QPalette::PlaceholderText);
    auto countFont = taskCount->font();
    countFont.setPixelSize(Theme::metric("fontCaption"));
    taskCount->setFont(countFont);
    layout->addWidget(taskCount);
    layout->addSpacing(Theme::metric("spaceXs"));

    taskList = new QListWidget(this);
    taskList->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    taskList->setFrameShape(QFrame::NoFrame);
    taskList->setStyleSheet(Theme::style(Theme::flatList));
    taskList->setMouseTracking(true);
    taskList->viewport()->setAttribute(Qt::WA_Hover);
    taskList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    taskList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    taskList->setContextMenuPolicy(Qt::CustomContextMenu);
    taskList->setItemDelegate(new TaskCardDelegate([this](const int id) {
        showTaskComments(taskById(id));
    }, [this](const int id) {
        showTaskPlanningDialog(this, apiClient, taskById(id));
    }, [this](const int id) {
        QMetaObject::invokeMethod(this, [this, id] { showTask(id); }, Qt::QueuedConnection);
    }, taskList));
    layout->addWidget(taskList, 1);

    connect(contextFilter, &QComboBox::currentIndexChanged, this, &TaskView::renderTasks);
    connect(search, &QLineEdit::textChanged, this, &TaskView::renderTasks);
    connect(statusFilter, &QComboBox::currentIndexChanged, this, &TaskView::renderTasks);
    connect(priorityFilter, &QComboBox::currentIndexChanged, this, &TaskView::renderTasks);
    connect(taskList, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        if (const int id = item->data(routineHeaderRole).toInt()) {
            const auto routine = std::ranges::find(routines, id, &Routine::id);
            if (routine != routines.end()) {
                showRoutineDetail(this, apiClient, *routine);
            }
        } else {
            showTaskEditDialog(this, apiClient, taskById(item->data(Qt::UserRole).toInt()));
        }
    });
    connect(taskList, &QListWidget::customContextMenuRequested, this, &TaskView::showTaskMenu);
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &received) {
                tasks = received;
                updateContextCounts();
                renderTasks();
                if (taskToShow) {
                    QMetaObject::invokeMethod(this, [this, id = *taskToShow] { showTask(id); }, Qt::QueuedConnection);
                }
            });
    connect(&apiClient, &ApiClient::routinesReceived, this, [this](const std::vector<Routine> &received) {
        routines = received;
        renderTasks();
    });
    const auto refreshRoutines = [this] { apiClient.getRoutines(); };
    connect(&apiClient, &ApiClient::routineCreated, this, refreshRoutines);
    connect(&apiClient, &ApiClient::routinesChanged, this, refreshRoutines);
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, refreshRoutines);
    apiClient.getRoutines();
    auto *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, [this] {
        if (isVisible()) {
            updateContextCounts();
            renderTasks();
        }
    });
    clock->start(60'000);
    connect(&apiClient, &ApiClient::contextsReceived, this,
            [this](const std::vector<Context> &received) {
                contexts = received;
                renderContextFilter();
                renderTasks();
            });
    connect(&apiClient, &ApiClient::metadataReceived, this, [this] {
        renderFilters();
        renderTasks();
    });

    renderContextFilter();
    renderFilters();
    renderTasks();
}

int TaskView::selectedContextId() const {
    return contextFilter->currentIndex() == -1 ? ALL_TASKS : contextFilter->currentData().toInt();
}

void TaskView::renderContextFilter() {
    const QSignalBlocker blocker(contextFilter);
    const int selectedId = selectedContextId();
    contextFilter->clear();

    const auto addEntry = [this](const QString &title, const int id, const QIcon &icon = {}) {
        const int row = contextFilter->count();
        contextFilter->addItem(icon, title, id);
        contextFilter->setItemData(row, title, Qt::ToolTipRole);
        return row;
    };
    addEntry("Alle Aufgaben", ALL_TASKS);
    addEntry("Ohne Kontext", WITHOUT_CONTEXT);
    for (const Context &context : contexts) {
        const int row = addEntry(context.title, context.id, contextIcon(context.icon));
        if (context.color.isValid()) {
            contextFilter->setItemData(row, QBrush(contextTint(context.color)), Qt::BackgroundRole);
        }
    }

    updateContextCounts();
    contextFilter->setCurrentIndex(qMax(0, contextFilter->findData(selectedId)));
}

void TaskView::renderFilters() {
    const auto populate = [](QComboBox *filter, const QString &allLabel, const std::vector<MetadataItem> &values) {
        const QSignalBlocker blocker(filter);
        const int selected = filter->currentData().toInt();
        filter->clear();
        filter->addItem(allLabel, ALL_FILTER_VALUES);
        for (const MetadataItem &value : values) {
            filter->addItem(value.displayName.value_or(value.name), value.id);
        }
        filter->setCurrentIndex(qMax(0, filter->findData(selected)));
    };

    const auto &metadata = apiClient.metadata();
    populate(statusFilter, "Alle Status", metadata.systemTaskStates);
    populate(priorityFilter, "Alle Prioritäten", metadata.systemTaskPriorities);
}

void TaskView::updateContextCounts() {
    QHash<int, int> openCounts;
    const auto now = QDateTime::currentDateTimeUtc();
    for (const Task &task : tasks) {
        if (!task.isOpen() || (task.routine && !task.routine->isCurrent(now))) {
            continue;
        }
        ++openCounts[ALL_TASKS];
        if (task.contextIds.empty()) {
            ++openCounts[WITHOUT_CONTEXT];
        }
        for (const int id : task.contextIds) {
            ++openCounts[id];
        }
    }
    for (int row = 0; row < contextFilter->count(); ++row) {
        const int count = openCounts.value(contextFilter->itemData(row).toInt());
        contextFilter->setItemData(row, count, comboBoxCountRole);
        contextFilter->setItemData(row, count == 1
            ? QString("1 offene Aufgabe") : QString("%1 offene Aufgaben").arg(count),
            Qt::AccessibleDescriptionRole);
    }
}

void TaskView::renderTasks() {
    const QString query = search->text().trimmed();
    const int contextId = selectedContextId();
    const int statusId = statusFilter->currentData().toInt();
    const int priorityId = priorityFilter->currentData().toInt();
    const auto &metadata = apiClient.metadata();
    const auto *currentItem = taskList->currentItem();
    const int selectedRoutine = currentItem ? currentItem->data(routineHeaderRole).toInt() : 0;
    const std::optional<int> selectedId = taskToShow ? taskToShow
        : currentItem ? std::optional(currentItem->data(Qt::UserRole).toInt()) : std::nullopt;
    QListWidgetItem *selectedItem = nullptr;
    taskList->clear();
    const auto matchesTask = [&](const Task &task) {
        const bool matchesContext = contextId == ALL_TASKS
            || (contextId == WITHOUT_CONTEXT && task.contextIds.empty())
            || std::ranges::contains(task.contextIds, contextId);
        return matchesContext && (statusId == ALL_FILTER_VALUES || task.stateId == statusId)
            && (priorityId == ALL_FILTER_VALUES || task.priorityId == priorityId);
    };
    const auto appendTask = [&](const Task &task) {
        auto *item = new QListWidgetItem(task.name);
        item->setData(Qt::UserRole, task.id);
        item->setData(routineChildRole, task.routine.has_value());

        QStringList details;
        const auto state = std::ranges::find(metadata.systemTaskStates, task.stateId, &MetadataItem::id);
        if (state != metadata.systemTaskStates.end()) {
            const QColor color = taskStatusColor(state->name);
            if (color.isValid()) {
                const QString status = state->displayName.value_or(state->name);
                item->setData(TASK_STATUS_ROLE, status);
                item->setData(TASK_STATUS_COLOR_ROLE, color);
                details.append(status);
            }
        }
        if (const auto *priority = importantTaskPriority(metadata, task.priorityId)) {
            item->setData(TASK_IMPORTANT_ROLE, true);
            details.append("Priorität: " + priority->displayName.value_or(priority->name));
        }
        if (!task.comments.empty()) {
            item->setData(TASK_COMMENT_COUNT_ROLE, static_cast<qint64>(task.comments.size()));
            details.append(task.comments.size() == 1 ? "1 Kommentar"
                : QString("%1 Kommentare").arg(task.comments.size()));
        }
        if (task.planningCount > 0) {
            item->setData(TASK_PLANNING_COUNT_ROLE, task.planningCount);
            details.append(task.planningCount == 1 ? "1 Planung"
                : QString("%1 Planungen").arg(task.planningCount));
        }
        QStringList cardDetails;
        if (task.routine) {
            cardDetails.append(routineTaskTimeText(task));
        }
        if (!task.domainNodeName.isEmpty()) {
            cardDetails.append("Aufschrieb: " + task.domainNodeName);
        }
        if (task.dueAt.isValid()) {
            cardDetails.append("Fällig am " + task.dueAt.toString("dd.MM.yyyy, HH:mm"));
        }
        item->setData(TASK_DETAILS_ROLE, cardDetails);
        details.append(cardDetails);
        item->setData(TASK_RELATIONS_ROLE, QVariant::fromValue(task.relations));
        for (const TaskRelation &relation : task.relations) {
            details.append(taskRelationSentenceTemplate(relation.type).arg(relation.relatedTaskName));
        }
        item->setData(Qt::AccessibleDescriptionRole, details.join("  ·  "));
        item->setToolTip(task.name);
        taskList->addItem(item);
        if (selectedId == task.id) {
            selectedItem = item;
        }
    };

    for (const Task &task : tasks) {
        if (!task.routine && matchesTask(task) && task.name.contains(query, Qt::CaseInsensitive)) {
            appendTask(task);
        }
    }

    const auto now = QDateTime::currentDateTimeUtc();
    QHash<int, std::vector<const Task *>> currentTasks;
    for (const Task &task : tasks) {
        if (task.routine && task.routine->isCurrent(now)) {
            currentTasks[task.routine->routineId].push_back(&task);
        }
    }
    for (const Routine &routine : routines) {
        auto current = currentTasks.value(routine.id);
        const bool titleMatches = routine.settings.name.contains(query, Qt::CaseInsensitive);
        const bool hasMatch = std::ranges::any_of(current, [&](const Task *task) {
            return matchesTask(*task) && (titleMatches || task->name.contains(query, Qt::CaseInsensitive));
        });
        if (!hasMatch && !(current.empty() && titleMatches && contextId == ALL_TASKS
                           && statusId == ALL_FILTER_VALUES && priorityId == ALL_FILTER_VALUES)) {
            continue;
        }

        QStringList details;
        if (current.empty()) {
            details.append(routine.nextScheduledAt.isValid()
                ? "Nächste Ausführung am " + germanUiLocale().toString(
                    routine.nextScheduledAt.toLocalTime(), "dd.MM.yyyy, HH:mm")
                : QStringLiteral("Kein laufender Ausführungszeitraum"));
        } else {
            const auto open = std::ranges::count_if(current, [](const Task *task) { return task->isOpen(); });
            const auto done = std::ranges::count_if(current, [](const Task *task) { return task->stateId == 3; });
            const auto unscheduled = std::ranges::count_if(current, [](const Task *task) {
                return task->isOpen() && !task->routine->scheduledAt.isValid();
            });
            details.append(routineWindowText(*current.front()));
            details.last() += done == current.size() ? " · Alle Ausführungen erledigt"
                : QString(" · %1 von %2 Ausführungen erledigt").arg(done).arg(current.size());
            if (open > 0) {
                const auto openText = open == 1 ? QStringLiteral("1 offene Ausführung")
                                                : QString("%1 offene Ausführungen").arg(open);
                details.append(openText + (unscheduled == 0 ? QStringLiteral(" · Alle verplant")
                    : QString(" · %1 noch nicht verplant").arg(unscheduled)));
            } else if (done != current.size()) {
                details.append("Keine offenen Ausführungen");
            }
        }
        auto *item = new QListWidgetItem(routine.settings.name, taskList);
        item->setData(routineHeaderRole, routine.id);
        item->setData(TASK_DETAILS_ROLE, details);
        item->setData(Qt::AccessibleDescriptionRole, details.join(" · "));
        if (!taskToShow && selectedRoutine == routine.id) {
            selectedItem = item;
        }
        std::ranges::sort(current, {}, [](const Task *task) { return task->id; });
        for (const Task *task : current) {
            if (task->isOpen() && matchesTask(*task) && (titleMatches || task->name.contains(query, Qt::CaseInsensitive))) {
                appendTask(*task);
            }
        }
    }
    if (selectedItem) {
        taskList->setCurrentItem(selectedItem);
        taskList->scrollToItem(selectedItem);
        taskToShow.reset();
    }

    const int count = taskList->count();
    taskCount->setText(count == 0 ? QStringLiteral("Keine Aufgaben in der Liste")
        : count == 1 ? QStringLiteral("1 Aufgabe in der Liste")
        : QString("%1 Aufgaben in der Liste").arg(count));
}

const Task &TaskView::taskById(const int id) const {
    return *std::ranges::find(tasks, id, &Task::id);
}

void TaskView::openCreateDialog() {
    showTaskCreateDialog(this, apiClient, selectedContextId());
}

void TaskView::showTask(const int id) {
    const QSignalBlocker searchBlocker(search);
    const QSignalBlocker contextBlocker(contextFilter);
    const QSignalBlocker statusBlocker(statusFilter);
    const QSignalBlocker priorityBlocker(priorityFilter);
    search->clear();
    contextFilter->setCurrentIndex(0);
    statusFilter->setCurrentIndex(0);
    priorityFilter->setCurrentIndex(0);
    taskToShow = id;
    renderTasks();
    taskList->setFocus();
    if (taskToShow) {
        const auto task = std::ranges::find(tasks, id, &Task::id);
        if (task != tasks.end()) {
            taskToShow.reset();
            showTaskEditDialog(this, apiClient, *task);
        }
    }
}

void TaskView::showTaskComments(const Task &task) {
    auto comments = task.comments;
    showCommentsDialog(this, apiClient, task.id, "Kommentare – " + task.name, comments);
    apiClient.getTasks();
}

void TaskView::showTaskMenu(const QPoint &position) {
    const auto *item = taskList->itemAt(position);
    if (!item) {
        return;
    }
    if (const int id = item->data(routineHeaderRole).toInt()) {
        const auto routine = std::ranges::find(routines, id, &Routine::id);
        if (routine != routines.end()) {
            showRoutineDetail(this, apiClient, *routine);
        }
        return;
    }
    showTaskActions(this, apiClient, taskById(item->data(Qt::UserRole).toInt()),
        taskList->viewport()->mapToGlobal(position), [this](const int id) { showTask(id); });
}

void showTaskActions(QWidget *parent, ApiClient &apiClient, const Task &selectedTask, const QPoint &position,
                     const std::function<void(int)> &openTask) {
    const Task task = selectedTask;
    QMenu menu(parent);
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
    if (!selected) {
        return;
    }
    if (selected == edit) {
        showTaskEditDialog(parent, apiClient, task);
    } else if (selected == reminder || selected == appointment) {
        if (const auto entry = showTaskScheduleDialog(parent, task, selected == reminder)) {
            apiClient.createCalendarEntry(*entry);
        }
    } else if (selected == planning) {
        showTaskPlanningDialog(parent, apiClient, task);
    } else if (selected == feature) {
        emit apiClient.routineFeatureRequested(task.routine->systemTypeKey);
        if (auto *dialog = qobject_cast<QDialog *>(parent)) {
            dialog->accept();
        }
    } else if (selected == relations) {
        if (const auto linked = showTaskRelationsDialog(parent, apiClient, task.id, task.name)) {
            openTask(*linked);
        }
    } else if (selected == comments) {
        auto taskComments = task.comments;
        showCommentsDialog(parent, apiClient, task.id, "Kommentare – " + task.name, taskComments);
        apiClient.getTasks();
    } else if (selected == history) {
        showVersionHistoryDialog(parent, apiClient, task.id, "Versionshistorie – " + task.name);
    } else if (selected == remove) {
        apiClient.deleteTask(task.id);
    }
}
