#include "TaskView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CalendarEntryDialog.h"
#include "CommentUi.h"
#include "ContextMenuStyle.h"
#include "DomainNodeLink.h"
#include "EntryLink.h"
#include "ListUi.h"
#include "RoutineView.h"
#include "TaskEditDialog.h"
#include "TaskLink.h"
#include "TaskPriority.h"
#include "TaskRelationRow.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDateTime>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>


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
constexpr int TASK_RELATION_COUNT_ROLE = Qt::UserRole + 7;
constexpr int routineHeaderRole = Qt::UserRole + 8;
constexpr int routineChildRole = Qt::UserRole + 9;
constexpr int TASK_PERSON_NAMES_ROLE = Qt::UserRole + 10;
constexpr int hasContextRole = Qt::UserRole + 11;
constexpr int noteLinkWidthRole = Qt::UserRole + 12;

constexpr int taskCardInset = 24;
constexpr int taskCardMinHeight = 56;
constexpr int taskCardTopPadding = 12;
constexpr int taskCardBottomPadding = 16;
constexpr int routineTaskIndent = 28;
constexpr int taskLineHeight = 22;
constexpr int priorityDotSize = 7;
constexpr int priorityWidth = priorityDotSize + 9;
constexpr int indicatorIconSize = 14;
constexpr int indicatorIconGap = 4;
constexpr int indicatorGap = 10;
constexpr int personCardGap = 4;
constexpr int personCardPadding = 6;
constexpr int personCardHeight = 18;

class ContextLink final : public EntryLink {
public:
    ContextLink(ApiClient &apiClient, const Context &context, QWidget *parent)
        : EntryLink(contextIcon(context.icon), context.title, Presentation::Compact, parent) {
        if (icon().isNull()) {
            setIconSize(QSize(0, 0));
        }
        connect(this, &QPushButton::clicked, this, [&apiClient, id = context.id] {
            emit apiClient.contextOpenRequested(id);
        });
    }
};

struct TaskCardLinks final : QWidget {
    using QWidget::QWidget;

    QWidget *contextRow = nullptr;
    EntryLink *noteLink = nullptr;
    QWidget *relationRows = nullptr;
};

struct TaskCardLine {
    struct PersonCard {
        QString name;
        QRect rect;
    };

    TaskCardLine(const QStyleOptionViewItem &option, const QModelIndex &index)
        : titleFont(option.font), detailFont(option.font),
          details(index.data(TASK_DETAILS_ROLE).toStringList()),
          status(index.data(TASK_STATUS_ROLE).toString()) {
        const bool isRoutineHeader = index.data(routineHeaderRole).toBool();
        titleFont.setPixelSize(Theme::metric(isRoutineHeader ? "fontBody" : "fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics titleMetrics(titleFont);
        const QFontMetrics detailMetrics(detailFont);

        const int cardTop = option.rect.top() + (option.rect.height() == taskCardMinHeight
            ? (option.rect.height() - taskLineHeight) / 2 : taskCardTopPadding);
        const bool hasContext = index.data(hasContextRole).toBool();
        const int lineTop = cardTop + (hasContext ? taskLineHeight : 0);
        const int indent = index.data(routineChildRole).toBool() ? routineTaskIndent : 0;
        const int iconSpace = isRoutineHeader ? 24 : 0;
        bounds = QRect(option.rect.left() + taskCardInset + indent + iconSpace, lineTop,
            qMax(0, option.rect.width() - 2 * taskCardInset - indent - iconSpace), taskLineHeight);
        const int statusWidth = qMin(detailMetrics.horizontalAdvance(status), bounds.width());
        statusRect = QRect(bounds.right() + 1 - statusWidth, lineTop, statusWidth, taskLineHeight);
        const int titleRight = status.isEmpty() ? bounds.right() + 1 : statusRect.left() - 16;
        const int bodyLeft = bounds.left() + priorityWidth;
        const int bodyWidth = qMax(0, bounds.right() + 1 - bodyLeft);
        if (hasContext) {
            contextRect = QRect(bodyLeft, cardTop, bodyWidth, taskLineHeight);
        }
        int titleLeft = bodyLeft;
        const int preferredNoteWidth = index.data(noteLinkWidthRole).toInt();
        const int arrowSpace = indicatorIconSize + 2 * indicatorIconGap;
        const int noteWidth = qMin(preferredNoteWidth, (titleRight - bodyLeft) / 2 - arrowSpace);
        if (noteWidth > 0) {
            noteRect = QRect(bodyLeft, lineTop, noteWidth, taskLineHeight);
            noteArrowRect = QRect(bodyLeft + noteWidth + indicatorIconGap,
                lineTop + (taskLineHeight - indicatorIconSize) / 2, indicatorIconSize, indicatorIconSize);
            titleLeft += noteWidth + arrowSpace;
        }
        content = QRect(titleLeft, lineTop, qMax(0, titleRight - titleLeft), taskLineHeight);

        const auto indicatorWidth = [&detailMetrics, &index](const int role) {
            const QString count = index.data(role).toString();
            return count.isEmpty() ? 0 : indicatorIconSize + indicatorIconGap + detailMetrics.horizontalAdvance(count);
        };
        const int commentWidth = indicatorWidth(TASK_COMMENT_COUNT_ROLE);
        const int planningWidth = indicatorWidth(TASK_PLANNING_COUNT_ROLE);
        const int indicatorsWidth = commentWidth + planningWidth
            + (commentWidth > 0 ? indicatorGap : 0) + (planningWidth > 0 ? indicatorGap : 0);
        const int titleAndPeopleWidth = qMax(0, content.width() - indicatorsWidth);
        const QStringList names = index.data(TASK_PERSON_NAMES_ROLE).toStringList();
        const int nameInset = 2 * personCardPadding + indicatorIconSize + indicatorIconGap;
        const int firstCardSpace = names.isEmpty() ? 0
            : qMin(indicatorGap + nameInset + detailMetrics.horizontalAdvance(names.front()), titleAndPeopleWidth / 2);
        const int titleWidth = titleAndPeopleWidth - firstCardSpace;
        title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, titleWidth);
        titleRect = QRect(titleLeft, lineTop, titleWidth, taskLineHeight);
        indicatorsLeft = titleLeft + titleMetrics.horizontalAdvance(title);
        if (!names.isEmpty() && bodyWidth > nameInset) {
            int x = indicatorsLeft + indicatorGap;
            int right = titleLeft + titleAndPeopleWidth;
            for (const QString &name : names) {
                const int width = qMin(bodyWidth, nameInset + detailMetrics.horizontalAdvance(name));
                if (x + width > right) {
                    ++extraPersonLines;
                    x = bodyLeft;
                    right = bounds.right() + 1;
                }
                const int y = lineTop + extraPersonLines * taskLineHeight + (taskLineHeight - personCardHeight) / 2;
                people.push_back({name, QRect(x, y, width, personCardHeight)});
                if (extraPersonLines == 0) {
                    indicatorsLeft = x + width;
                }
                x += width + personCardGap;
            }
        }
        commentRect = QRect(indicatorsLeft + indicatorGap, lineTop, commentWidth, taskLineHeight).intersected(content);
        const int planningLeft = indicatorsLeft + indicatorGap + (commentWidth > 0 ? indicatorGap + commentWidth : 0);
        planningRect = QRect(planningLeft, lineTop, planningWidth, taskLineHeight).intersected(content);
    }

    QFont titleFont;
    QFont detailFont;
    QStringList details;
    QString status;
    QString title;
    QRect bounds;
    QRect content;
    QRect contextRect;
    QRect noteRect;
    QRect noteArrowRect;
    QRect statusRect;
    QRect titleRect;
    QRect commentRect;
    QRect planningRect;
    int indicatorsLeft;
    int extraPersonLines = 0;
    std::vector<PersonCard> people;
};

class TaskCardDelegate final : public QStyledItemDelegate {
public:
    TaskCardDelegate(
        std::function<void(int)> openComments, std::function<void(int)> openPlanning,
        QListWidget *list
    ) : QStyledItemDelegate(list), list(*list), openComments(std::move(openComments)),
        openPlanning(std::move(openPlanning)) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int detailCount = static_cast<int>(index.data(TASK_DETAILS_ROLE).toStringList().size());
        const int relationCount = index.data(TASK_RELATION_COUNT_ROLE).toInt();
        const int contextLines = index.data(hasContextRole).toBool() ? 1 : 0;
        int personLines = 0;
        if (!index.data(TASK_PERSON_NAMES_ROLE).toStringList().isEmpty()) {
            auto sizingOption = option;
            sizingOption.rect.setWidth(list.viewport()->width());
            personLines = TaskCardLine(sizingOption, index).extraPersonLines;
        }
        return {0, qMax(taskCardMinHeight, taskCardTopPadding + taskCardBottomPadding
            + (1 + contextLines + personLines + detailCount + relationCount) * taskLineHeight)};
    }

    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override {
        auto *links = static_cast<TaskCardLinks *>(editor);
        const TaskCardLine line(option, index);
        const auto origin = option.rect.topLeft();
        links->setGeometry(option.rect);
        if (links->contextRow) {
            links->contextRow->setGeometry(line.contextRect.translated(-origin));
        }
        if (links->noteLink) {
            links->noteLink->setGeometry(line.noteRect.translated(-origin));
            links->noteLink->setVisible(!line.noteRect.isEmpty());
        }
        if (links->relationRows) {
            const int height = index.data(TASK_RELATION_COUNT_ROLE).toInt() * taskLineHeight;
            links->relationRows->setGeometry(line.bounds.left() + priorityWidth - origin.x(),
                option.rect.height() - taskCardBottomPadding - height,
                qMax(0, line.bounds.width() - priorityWidth), height);
        }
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

        if (!line.noteArrowRect.isEmpty()) {
            noteArrowIcon.paint(painter, line.noteArrowRect);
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
        for (const auto &person : line.people) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Theme::color("borderSubtle"));
            painter->setBrush(Theme::color("surfaceInput"));
            painter->drawRoundedRect(person.rect.adjusted(0, 0, -1, -1),
                Theme::metric("radiusMd"), Theme::metric("radiusMd"));
            painter->restore();
            const int iconLeft = person.rect.left() + personCardPadding;
            personIcon.paint(painter, QRect(iconLeft, person.rect.top() + (personCardHeight - indicatorIconSize) / 2,
                indicatorIconSize, indicatorIconSize));
            const QRect nameRect = person.rect.adjusted(personCardPadding + indicatorIconSize + indicatorIconGap,
                0, -personCardPadding, 0);
            painter->setPen(textColor);
            painter->drawText(nameRect, Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(person.name, Qt::ElideRight, nameRect.width()));
        }

        painter->setPen(detailColor);
        QRect detailLine = line.bounds.adjusted(priorityWidth, 0, 0, 0);
        detailLine.translate(0, line.extraPersonLines * taskLineHeight);
        for (const QString &detail : line.details) {
            detailLine.translate(0, taskLineHeight);
            painter->drawText(detailLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(detail, Qt::ElideRight, detailLine.width()));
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
        const bool hit = planning || line.commentRect.contains(point);
        if (type == QEvent::MouseButtonRelease) {
            const bool clicked = hit && pressedItem == index && pressedPlanning == planning;
            pressedItem = QModelIndex{};
            if (clicked) {
                (planning ? openPlanning : openComments)(index.data(Qt::UserRole).toInt());
            }
        } else {
            pressedItem = hit ? index : QModelIndex{};
            pressedPlanning = planning;
        }
        return hit;
    }

private:
    const QListWidget &list;
    std::function<void(int)> openComments;
    std::function<void(int)> openPlanning;
    QPersistentModelIndex pressedItem;
    bool pressedPlanning = false;
    const QIcon commentIcon = Icons::get(Icons::Comments);
    const QIcon planningIcon = Icons::get(Icons::Clock);
    const QIcon personIcon = Icons::get(Icons::Person);
    const QIcon noteArrowIcon = Icons::get(Icons::ArrowRight, Theme::color("textSecondary"));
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
    taskList->setResizeMode(QListView::Adjust);
    taskList->setContextMenuPolicy(Qt::CustomContextMenu);
    taskList->setItemDelegate(new TaskCardDelegate([this](const int id) {
        TaskLink::showComments(this, apiClient, taskById(id));
    }, [this](const int id) {
        showTaskPlanningDialog(this, apiClient, taskById(id));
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
    QHash<int, const Task *> tasksById;
    for (const Task &task : tasks) {
        tasksById.insert(task.id, &task);
    }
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
        TaskCardLinks *links = nullptr;
        const auto ensureLinks = [&] {
            if (!links) {
                links = new TaskCardLinks(taskList->viewport());
            }
        };
        auto linkFont = taskList->font();
        linkFont.setPixelSize(Theme::metric("fontCaption"));
        QHBoxLayout *contextLayout = nullptr;
        for (const int id : task.contextIds) {
            const auto context = std::ranges::find(contexts, id, &Context::id);
            if (context == contexts.end()) {
                continue;
            }
            ensureLinks();
            if (!contextLayout) {
                links->contextRow = new QWidget(links);
                contextLayout = new QHBoxLayout(links->contextRow);
                contextLayout->setContentsMargins(0, 0, 0, 0);
                contextLayout->setSpacing(0);
                auto *icon = new QLabel(links->contextRow);
                icon->setPixmap(Icons::get(Icons::Category).pixmap(Theme::iconSize("iconTiny"),
                    icon->devicePixelRatioF()));
                contextLayout->addWidget(icon);
                item->setData(hasContextRole, true);
            }
            auto *link = new ContextLink(apiClient, *context, links->contextRow);
            link->setFont(linkFont);
            contextLayout->addWidget(link);
            details.append("Kontext: " + context->title);
        }
        if (contextLayout) {
            contextLayout->addStretch();
        }
        if (task.domainNodeId && !task.domainNodeName.isEmpty()) {
            ensureLinks();
            links->noteLink = DomainNodeLink::createInline(apiClient, *task.domainNodeId, task.domainNodeName, links);
            links->noteLink->setFont(linkFont);
            item->setData(noteLinkWidthRole, links->noteLink->sizeHint().width());
            details.append("Stammt aus dem Aufschrieb " + task.domainNodeName);
        }

        QStringList cardDetails;
        if (task.routine) {
            cardDetails.append(routineTaskTimeText(task));
        }
        if (task.dueAt.isValid()) {
            cardDetails.append("Fällig am " + task.dueAt.toString("dd.MM.yyyy, HH:mm"));
        }
        item->setData(TASK_DETAILS_ROLE, cardDetails);
        details.append(cardDetails);
        QStringList personNames;
        QVBoxLayout *relationLayout = nullptr;
        int relationCount = 0;
        for (const TaskRelation &relation : task.relations) {
            if (relation.targetKind == TaskRelationTarget::Person) {
                personNames.append(relation.targetName);
                continue;
            }
            const auto *relatedTask = tasksById.value(relation.targetId);
            if (!relatedTask) {
                continue;
            }
            if (!relationLayout) {
                ensureLinks();
                links->relationRows = new QWidget(links);
                relationLayout = new QVBoxLayout(links->relationRows);
                relationLayout->setContentsMargins(0, 0, 0, 0);
                relationLayout->setSpacing(0);
            }
            if (auto *row = createTaskRelationRow(apiClient, *relatedTask, relation.type,
                                                  TaskRelationRowSize::Compact, links->relationRows)) {
                row->setFixedHeight(taskLineHeight);
                relationLayout->addWidget(row);
                details.append(row->accessibleDescription());
                ++relationCount;
            }
        }
        item->setData(TASK_RELATION_COUNT_ROLE, relationCount);
        item->setData(TASK_PERSON_NAMES_ROLE, personNames);
        details.append(personNames);
        item->setData(Qt::AccessibleDescriptionRole, details.join("  ·  "));
        item->setToolTip((QStringList{task.name} + personNames).join('\n'));
        taskList->addItem(item);
        if (links) {
            taskList->setItemWidget(item, links);
        }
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
    TaskLink::showMenu(this, apiClient, taskById(item->data(Qt::UserRole).toInt()),
                       taskList->viewport()->mapToGlobal(position));
}
