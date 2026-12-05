#include "TaskView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CalendarEntryDialog.h"
#include "CalendarEntryLink.h"
#include "CommentUi.h"
#include "ContextMenuStyle.h"
#include "DomainNodeLink.h"
#include "EntryLink.h"
#include "ListUi.h"
#include "RoutineView.h"
#include "TaskEditDialog.h"
#include "TaskLink.h"
#include "TaskRatingBadges.h"
#include "TaskRelationRow.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDateTime>
#include <QHash>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>


namespace {
constexpr int ALL_TASKS = -1;
constexpr int WITHOUT_CONTEXT = 0;
constexpr int ALL_FILTER_VALUES = 0;
constexpr int TASK_RATINGS_ROLE = Qt::UserRole + 1;
constexpr int TASK_STATUS_ROLE = Qt::UserRole + 2;
constexpr int TASK_STATUS_COLOR_ROLE = Qt::UserRole + 3;
constexpr int TASK_COMMENT_COUNT_ROLE = Qt::UserRole + 4;
constexpr int TASK_PLANNING_TEXT_ROLE = Qt::UserRole + 5;
constexpr int TASK_DETAILS_ROLE = Qt::UserRole + 6;
constexpr int TASK_RELATION_COUNT_ROLE = Qt::UserRole + 7;
constexpr int routineHeaderRole = Qt::UserRole + 8;
constexpr int routineChildRole = Qt::UserRole + 9;
constexpr int TASK_PERSON_NAMES_ROLE = Qt::UserRole + 10;
constexpr int TASK_BREADCRUMB_ROLE = Qt::UserRole + 11;
constexpr int TASK_DUE_AT_ROLE = Qt::UserRole + 12;

constexpr int taskCardInset = 24;
constexpr int taskCardMinHeight = 56;
constexpr int taskCardTopPadding = 12;
constexpr int taskCardBottomPadding = 16;
constexpr int routineTaskIndent = 28;
constexpr int taskLineHeight = 22;
constexpr int indicatorIconSize = 14;
constexpr int indicatorIconGap = 4;
constexpr int indicatorGap = 10;
constexpr int personCardGap = 4;
constexpr int personCardPadding = 6;
constexpr int personCardHeight = 18;
constexpr int reminderDueSeconds = 15 * 60;
constexpr qint64 millisecondsPerMinute = 60'000;
constexpr qint64 millisecondsPerHour = 60 * millisecondsPerMinute;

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

struct DueDisplay {
    QString text;
    int level = 0;
};

DueDisplay dueDisplay(const QDateTime &dueAt, const QDateTime &now) {
    if (!dueAt.isValid()) {
        return {};
    }

    const qint64 days = now.date().daysTo(dueAt.toLocalTime().date());
    if (dueAt < now) {
        if (days == 0) return {QStringLiteral("Seit heute überfällig"), 6};
        if (days == -1) return {QStringLiteral("Seit 1 Tag überfällig"), 6};
        return {QStringLiteral("Seit %1 Tagen überfällig").arg(-days), 6};
    }
    if (days == 0) return {QStringLiteral("Heute fällig"), 6};
    if (days == 1) return {QStringLiteral("Morgen fällig"), 5};

    const int level = days > 30 ? 1 : days >= 15 ? 2 : days >= 8 ? 3 : days >= 3 ? 4 : 5;
    return {QStringLiteral("Fällig in %1 Tagen").arg(days), level};
}

QString absoluteDueText(const QDateTime &dueAt) {
    return QStringLiteral("Fällig am %1").arg(germanUiLocale().toString(dueAt.toLocalTime(), "dd.MM.yyyy, HH:mm"));
}

struct TaskPlanning {
    const CalendarEntry *active = nullptr;
    const CalendarEntry *upcoming = nullptr;
    int upcomingCount = 0;
};

TaskPlanning currentPlanning(const std::vector<CalendarEntry> &entries, const QDateTime &now) {
    TaskPlanning planning;
    for (const CalendarEntry &entry : entries) {
        if (entry.startAt > now) {
            ++planning.upcomingCount;
            if (!planning.upcoming || entry.startAt < planning.upcoming->startAt) {
                planning.upcoming = &entry;
            }
        } else {
            const auto until = entry.endAt ? *entry.endAt : entry.startAt.addSecs(reminderDueSeconds);
            if (now < until && (!planning.active || entry.startAt > planning.active->startAt)) {
                planning.active = &entry;
            }
        }
    }
    return planning;
}

QString upcomingPlanningText(const QDateTime &start, const QDateTime &now, QDateTime &nextChange) {
    const QString time = start.time().toString("HH:mm 'Uhr'");
    const qint64 days = now.date().daysTo(start.date());
    if (days == 1) {
        return QStringLiteral("Morgen, %1").arg(time);
    }
    if (days > 1 && days <= 6) {
        return QStringLiteral("%1, %2").arg(germanUiLocale().dayName(start.date().dayOfWeek()), time);
    }
    if (days > 6) {
        return QStringLiteral("Am %1, %2").arg(start.date().toString("dd.MM."), time);
    }

    const qint64 remaining = now.msecsTo(start);
    if (remaining < millisecondsPerHour) {
        const qint64 minutes = (remaining - 1) / millisecondsPerMinute + 1;
        nextChange = qMin(nextChange, start.addMSecs(-(minutes - 1) * millisecondsPerMinute));
        return minutes == 1 ? QStringLiteral("In 1 Minute")
                            : QStringLiteral("In %1 Minuten").arg(minutes);
    }
    const qint64 hours = remaining / millisecondsPerHour;
    nextChange = qMin(nextChange, start.addMSecs(1 - hours * millisecondsPerHour));
    return hours == 1 ? QStringLiteral("In 1 Stunde") : QStringLiteral("In %1 Stunden").arg(hours);
}

struct TaskCardLinks final : QWidget {
    using QWidget::QWidget;

    QWidget *breadcrumb = nullptr;
    QWidget *relationRows = nullptr;
    CalendarEntryLink *planning = nullptr;
};

struct TaskCardLine {
    struct PersonCard {
        QString name;
        QRect rect;
    };

    TaskCardLine(const QStyleOptionViewItem &option, const QModelIndex &index)
        : titleFont(option.font), detailFont(option.font),
          details(index.data(TASK_DETAILS_ROLE).toStringList()),
          status(index.data(TASK_STATUS_ROLE).toString()),
          due(dueDisplay(index.data(TASK_DUE_AT_ROLE).toDateTime(), QDateTime::currentDateTime())) {
        const bool isRoutineHeader = index.data(routineHeaderRole).toBool();
        titleFont.setPixelSize(Theme::metric(isRoutineHeader ? "fontBody" : "fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics titleMetrics(titleFont);
        const QFontMetrics detailMetrics(detailFont);

        const int cardTop = option.rect.top() + (option.rect.height() == taskCardMinHeight
            ? (option.rect.height() - taskLineHeight) / 2 : taskCardTopPadding);
        const bool hasBreadcrumb = index.data(TASK_BREADCRUMB_ROLE).toBool();
        const int lineTop = cardTop + (hasBreadcrumb ? taskLineHeight : 0);
        const int indent = index.data(routineChildRole).toBool() ? routineTaskIndent : 0;
        const int iconSpace = isRoutineHeader ? 24 : 0;
        bounds = QRect(option.rect.left() + taskCardInset + indent + iconSpace, lineTop,
            qMax(0, option.rect.width() - 2 * taskCardInset - indent - iconSpace), taskLineHeight);
        const int bodyLeft = bounds.left();
        const int bodyWidth = bounds.width();
        if (hasBreadcrumb) {
            breadcrumbRect = QRect(bodyLeft, cardTop, bodyWidth, taskLineHeight);
        }

        const int gap = Theme::metric("spaceMd");
        int right = bounds.right() + 1;
        if (due.level > 0) {
            const int dueWidth = qMin(detailMetrics.horizontalAdvance(due.text) + 2 * Theme::metric("spaceSm"),
                bodyWidth / 2);
            const int height = Theme::metric("ratingBadgeHeight");
            dueRect = QRect(right - dueWidth, lineTop + (taskLineHeight - height) / 2, dueWidth, height);
            right -= dueWidth + gap;
        }
        if (!status.isEmpty()) {
            const int statusWidth = qMin(detailMetrics.horizontalAdvance(status), qMax(0, right - bodyLeft) / 3);
            statusRect = QRect(right - statusWidth, lineTop, statusWidth, taskLineHeight);
            right -= statusWidth + gap;
        }
        content = QRect(bodyLeft, lineTop, qMax(0, right - bodyLeft), taskLineHeight);

        const auto comments = index.data(TASK_COMMENT_COUNT_ROLE).toString();
        const int commentWidth = comments.isEmpty() ? 0
            : indicatorIconSize + indicatorIconGap + detailMetrics.horizontalAdvance(comments);
        const auto planning = index.data(TASK_PLANNING_TEXT_ROLE).toString();
        const int linkPadding = Theme::metric("spaceXs");
        const int planningWidth = planning.isEmpty() ? 0 : qMin(content.width() / 2,
            detailMetrics.horizontalAdvance(planning) + Theme::metric("iconTiny")
            + 3 * linkPadding + 2 * Theme::metric("borderWidth"));
        const int indicatorsWidth = commentWidth + planningWidth
            + (commentWidth > 0 ? indicatorGap : 0) + (planningWidth > 0 ? indicatorGap : 0);
        const int titleAndPeopleWidth = qMax(qMin(content.width(), titleMetrics.horizontalAdvance("…")),
            content.width() - indicatorsWidth);
        const QStringList names = index.data(TASK_PERSON_NAMES_ROLE).toStringList();
        const int nameInset = 2 * personCardPadding + indicatorIconSize + indicatorIconGap;
        const int firstCardSpace = names.isEmpty() ? 0
            : qMin(indicatorGap + nameInset + detailMetrics.horizontalAdvance(names.front()), titleAndPeopleWidth / 2);
        const int titleWidth = titleAndPeopleWidth - firstCardSpace;
        title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, titleWidth);
        titleRect = QRect(bodyLeft, lineTop, titleWidth, taskLineHeight);
        int indicatorsLeft = bodyLeft + titleMetrics.horizontalAdvance(title);
        if (!names.isEmpty() && bodyWidth > nameInset) {
            int x = indicatorsLeft + indicatorGap;
            int personRight = bodyLeft + titleAndPeopleWidth;
            for (const QString &name : names) {
                const int width = qMin(bodyWidth, nameInset + detailMetrics.horizontalAdvance(name));
                if (x + width > personRight) {
                    ++extraPersonLines;
                    x = bodyLeft;
                    personRight = bounds.right() + 1;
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
        planningRect = QRect(planningLeft, lineTop + (taskLineHeight - personCardHeight) / 2,
            planningWidth, personCardHeight).intersected(content);
    }

    QFont titleFont;
    QFont detailFont;
    QStringList details;
    QString status;
    DueDisplay due;
    QString title;
    QRect bounds;
    QRect content;
    QRect breadcrumbRect;
    QRect dueRect;
    QRect statusRect;
    QRect titleRect;
    QRect commentRect;
    QRect planningRect;
    int extraPersonLines = 0;
    std::vector<PersonCard> people;
};

class TaskCardDelegate final : public QStyledItemDelegate {
public:
    TaskCardDelegate(std::function<void(int)> openComments, QListWidget *list)
        : QStyledItemDelegate(list), list(*list), openComments(std::move(openComments)) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int detailCount = static_cast<int>(index.data(TASK_DETAILS_ROLE).toStringList().size());
        const int ratingLines = index.data(TASK_RATINGS_ROLE).isValid() ? 1 : 0;
        const int relationCount = index.data(TASK_RELATION_COUNT_ROLE).toInt();
        const int breadcrumbLines = index.data(TASK_BREADCRUMB_ROLE).toBool() ? 1 : 0;
        int personLines = 0;
        if (!index.data(TASK_PERSON_NAMES_ROLE).toStringList().isEmpty()) {
            auto sizingOption = option;
            sizingOption.rect.setWidth(list.viewport()->width());
            personLines = TaskCardLine(sizingOption, index).extraPersonLines;
        }
        return {0, qMax(taskCardMinHeight, taskCardTopPadding + taskCardBottomPadding
            + (1 + breadcrumbLines + personLines + ratingLines + detailCount + relationCount) * taskLineHeight)};
    }

    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override {
        auto *links = static_cast<TaskCardLinks *>(editor);
        const TaskCardLine line(option, index);
        const auto origin = option.rect.topLeft();
        links->setGeometry(option.rect);
        if (links->breadcrumb) {
            links->breadcrumb->setGeometry(line.breadcrumbRect.translated(-origin));
        }
        if (links->planning) {
            links->planning->setGeometry(line.planningRect.translated(-origin));
            links->planning->setVisible(line.planningRect.width() >= links->planning->minimumSizeHint().width());
        }
        if (links->relationRows) {
            const int height = index.data(TASK_RELATION_COUNT_ROLE).toInt() * taskLineHeight;
            links->relationRows->setGeometry(line.bounds.left() - origin.x(),
                option.rect.height() - taskCardBottomPadding - height,
                line.bounds.width(), height);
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
        if (!line.statusRect.isEmpty()) {
            painter->setFont(line.detailFont);
            painter->setPen(index.data(TASK_STATUS_COLOR_ROLE).value<QColor>());
            painter->drawText(line.statusRect,
                Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(line.status, Qt::ElideRight, line.statusRect.width()));
        }

        if (!line.dueRect.isEmpty()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setFont(line.detailFont);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::ratingBadgeBackground(line.due.level));
            const int radius = Theme::metric("radiusMd");
            painter->drawRoundedRect(line.dueRect, radius, radius);
            const int inset = Theme::metric("spaceSm");
            const QRect label = line.dueRect.adjusted(inset, 0, -inset, 0);
            painter->setPen(Theme::ratingBadgeText(line.due.level));
            painter->drawText(label, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                detailMetrics.elidedText(line.due.text, Qt::ElideRight, qMax(0, label.width())));
            painter->restore();
        }

        painter->save();
        painter->setClipRect(line.content, Qt::IntersectClip);
        painter->setFont(line.titleFont);
        painter->setPen(textColor);
        painter->drawText(line.titleRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, line.title);

        if (!line.commentRect.isEmpty()) {
            painter->setFont(line.detailFont);
            painter->setPen(detailColor);
            commentIcon.paint(painter, QRect(line.commentRect.left(),
                line.commentRect.top() + (taskLineHeight - indicatorIconSize) / 2,
                indicatorIconSize, indicatorIconSize));
            painter->drawText(line.commentRect.adjusted(indicatorIconSize + indicatorIconGap, 0, 0, 0),
                Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                index.data(TASK_COMMENT_COUNT_ROLE).toString());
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
        QRect detailLine = line.bounds;
        detailLine.translate(0, line.extraPersonLines * taskLineHeight);
        const auto ratings = index.data(TASK_RATINGS_ROLE).value<TaskRatingBadges>();
        if (!ratings.isEmpty()) {
            detailLine.translate(0, taskLineHeight);
            ratings.paint(*painter, detailLine);
        }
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

    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override {
        const auto dueAt = index.data(TASK_DUE_AT_ROLE).toDateTime();
        if (event->type() != QEvent::ToolTip || !dueAt.isValid()) {
            return QStyledItemDelegate::helpEvent(event, view, option, index);
        }
        const auto due = dueDisplay(dueAt, QDateTime::currentDateTime());
        const QString tooltip = index.data(Qt::ToolTipRole).toString() + '\n' + due.text + '\n' + absoluteDueText(dueAt);
        QToolTip::showText(event->globalPos(), QStringLiteral("<qt>%1</qt>")
            .arg(tooltip.toHtmlEscaped().replace('\n', "<br>")), view->viewport(), option.rect);
        return true;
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
        const bool hit = line.commentRect.contains(mouse->position().toPoint());
        if (type == QEvent::MouseButtonRelease) {
            const bool clicked = hit && pressedItem == index;
            pressedItem = QModelIndex{};
            if (clicked) {
                openComments(index.data(Qt::UserRole).toInt());
            }
        } else {
            pressedItem = hit ? index : QModelIndex{};
        }
        return hit;
    }

private:
    const QListWidget &list;
    std::function<void(int)> openComments;
    QPersistentModelIndex pressedItem;
    const QIcon commentIcon = Icons::get(Icons::Comments);
    const QIcon personIcon = Icons::get(Icons::Person);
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
    }, taskList));
    layout->addWidget(taskList, 1);

    cardClock = new QTimer(this);
    cardClock->setSingleShot(true);
    cardClock->setTimerType(Qt::PreciseTimer);
    connect(cardClock, &QTimer::timeout, this, &TaskView::refreshCardTimes);

    connect(contextFilter, &QComboBox::currentIndexChanged, this, &TaskView::renderTasks);
    connect(search, &QLineEdit::textChanged, this, &TaskView::renderTasks);
    connect(statusFilter, &QComboBox::currentIndexChanged, this, &TaskView::renderTasks);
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
    connect(&apiClient, &ApiClient::calendarEntriesReceived, this, [this](const std::vector<CalendarEntry> &entries) {
        taskPlannings.clear();
        for (const CalendarEntry &entry : entries) {
            if (entry.systemTaskId) {
                taskPlannings[*entry.systemTaskId].push_back(entry);
            }
        }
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
        return matchesContext && (statusId == ALL_FILTER_VALUES || task.stateId == statusId);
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
        QStringList tooltip{task.name};
        const auto state = std::ranges::find(metadata.systemTaskStates, task.stateId, &MetadataItem::id);
        if (state != metadata.systemTaskStates.end()) {
            const QColor color = taskStatusColor(state->name);
            if (color.isValid()) {
                const QString status = state->displayName.value_or(state->name);
                item->setData(TASK_STATUS_ROLE, status);
                item->setData(TASK_STATUS_COLOR_ROLE, color);
                details.append(status);
                tooltip.append(status);
            }
        }
        const TaskRatingBadges ratings(metadata, task);
        const auto ratingLabels = ratings.labels();
        if (!ratings.isEmpty()) {
            item->setData(TASK_RATINGS_ROLE, QVariant::fromValue(ratings));
            details.append(ratingLabels);
        }
        if (!task.comments.empty()) {
            item->setData(TASK_COMMENT_COUNT_ROLE, static_cast<qint64>(task.comments.size()));
            details.append(task.comments.size() == 1 ? "1 Kommentar"
                : QString("%1 Kommentare").arg(task.comments.size()));
        }
        TaskCardLinks *links = nullptr;
        const auto ensureLinks = [&] {
            if (!links) {
                links = new TaskCardLinks(taskList->viewport());
            }
        };
        auto linkFont = taskList->font();
        linkFont.setPixelSize(Theme::metric("fontCaption"));
        if (taskPlannings.contains(task.id)) {
            ensureLinks();
            links->planning = new CalendarEntryLink(apiClient, links);
            links->planning->setFont(linkFont);
            links->planning->hide();
        }
        QHBoxLayout *breadcrumbLayout = nullptr;
        const auto ensureBreadcrumb = [&] {
            if (!breadcrumbLayout) {
                ensureLinks();
                links->breadcrumb = new QWidget(links);
                breadcrumbLayout = new QHBoxLayout(links->breadcrumb);
                breadcrumbLayout->setContentsMargins(0, 0, 0, 0);
                breadcrumbLayout->setSpacing(0);
                item->setData(TASK_BREADCRUMB_ROLE, true);
            }
        };
        for (const int id : task.contextIds) {
            const auto context = std::ranges::find(contexts, id, &Context::id);
            if (context == contexts.end()) {
                continue;
            }
            const bool firstContext = !breadcrumbLayout;
            ensureBreadcrumb();
            if (firstContext) {
                auto *icon = new QLabel(links->breadcrumb);
                icon->setPixmap(Icons::get(Icons::Category).pixmap(Theme::iconSize("iconTiny"),
                    icon->devicePixelRatioF()));
                breadcrumbLayout->addWidget(icon);
            }
            auto *link = new ContextLink(apiClient, *context, links->breadcrumb);
            link->setFont(linkFont);
            breadcrumbLayout->addWidget(link);
            details.append("Kontext: " + context->title);
        }
        if (task.domainNodeId && !task.domainNodeName.isEmpty()) {
            const bool hasContext = breadcrumbLayout != nullptr;
            ensureBreadcrumb();
            if (hasContext) {
                auto *separator = new QLabel(QStringLiteral("›"), links->breadcrumb);
                separator->setFont(linkFont);
                separator->setForegroundRole(QPalette::PlaceholderText);
                breadcrumbLayout->addWidget(separator);
            }
            auto *link = DomainNodeLink::createInline(apiClient, *task.domainNodeId, task.domainNodeName, links->breadcrumb);
            link->setFont(linkFont);
            breadcrumbLayout->addWidget(link);
            details.append("Stammt aus dem Aufschrieb " + task.domainNodeName);
        }
        if (breadcrumbLayout) {
            breadcrumbLayout->addStretch();
        }

        QStringList cardDetails;
        if (task.routine) {
            cardDetails.append(routineTaskTimeText(task));
        }
        if (task.dueAt.isValid()) {
            item->setData(TASK_DUE_AT_ROLE, task.dueAt);
            details.append(absoluteDueText(task.dueAt));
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
        item->setToolTip((tooltip + ratingLabels + personNames).join('\n'));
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
                           && statusId == ALL_FILTER_VALUES)) {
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
    refreshCardTimes();
}

void TaskView::refreshCardTimes() {
    const auto now = QDateTime::currentDateTime();
    const auto midnight = now.date().addDays(1).startOfDay();
    QDateTime next;
    const auto refreshAt = [&next](const QDateTime &transition) {
        if (!next.isValid() || transition < next) {
            next = transition;
        }
    };
    for (int row = 0; row < taskList->count(); ++row) {
        auto *item = taskList->item(row);
        const auto dueAt = item->data(TASK_DUE_AT_ROLE).toDateTime();
        if (dueAt.isValid()) {
            refreshAt(dueAt >= now ? qMin(dueAt.addMSecs(1), midnight) : midnight);
        }
        auto *links = static_cast<TaskCardLinks *>(taskList->itemWidget(item));
        if (!links || !links->planning) {
            continue;
        }
        const auto entries = taskPlannings.constFind(item->data(Qt::UserRole).toInt());
        const auto planning = currentPlanning(entries.value(), now);
        QString text;
        if (planning.upcoming) {
            refreshAt(planning.upcoming->startAt);
        }
        if (const auto *active = planning.active) {
            refreshAt(midnight);
            if (active->endAt) {
                text = QStringLiteral("Läuft gerade · bis %1").arg(active->endAt->toLocalTime().toString("HH:mm 'Uhr'"));
                refreshAt(*active->endAt);
            } else {
                text = QStringLiteral("Jetzt fällig");
                refreshAt(active->startAt.addSecs(reminderDueSeconds));
            }
            links->planning->setEntry(*active, text);
        } else if (const auto *upcoming = planning.upcoming) {
            auto nextLabelChange = midnight;
            text = upcomingPlanningText(upcoming->startAt.toLocalTime(), now, nextLabelChange);
            refreshAt(nextLabelChange);
            if (planning.upcomingCount > 1) {
                text.prepend(QStringLiteral("Nächste Planung: "));
            }
            links->planning->setEntry(*upcoming, text);
        }
        item->setData(TASK_PLANNING_TEXT_ROLE, text);
    }

    taskList->doItemsLayout();
    taskList->viewport()->update();
    if (next.isValid()) {
        cardClock->start(static_cast<int>(qMax<qint64>(1, QDateTime::currentDateTime().msecsTo(next))));
    } else {
        cardClock->stop();
    }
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
    search->clear();
    contextFilter->setCurrentIndex(0);
    statusFilter->setCurrentIndex(0);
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
