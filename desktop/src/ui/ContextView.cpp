#include "ContextView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CalendarEntryDialog.h"
#include "CalendarEntryLink.h"
#include "ChipStyle.h"
#include "CommentUi.h"
#include "ContextLink.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "EntryLink.h"
#include "IconAppearanceEditor.h"
#include "IdeaEditDialog.h"
#include "ListUi.h"
#include "PersonLink.h"
#include "RoutineDialog.h"
#include "RoutineView.h"
#include "SidebarNavigation.h"
#include "TaskEditDialog.h"
#include "TaskLink.h"
#include "TaskRatingBadges.h"
#include "TaskRelationRow.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


namespace {
constexpr int ALL_CONTEXTS = -1;
constexpr int WITHOUT_CONTEXT = 0;
constexpr int ALL_FILTER_VALUES = 0;
constexpr int TASK_RATINGS_ROLE = Qt::UserRole + 1;
constexpr int TASK_STATUS_ROLE = Qt::UserRole + 2;
constexpr int TASK_STATUS_COLOR_ROLE = Qt::UserRole + 3;
constexpr int TASK_COMMENT_TEXT_ROLE = Qt::UserRole + 4;
constexpr int TASK_PLANNING_TEXT_ROLE = Qt::UserRole + 5;
constexpr int TASK_DETAILS_ROLE = Qt::UserRole + 6;
constexpr int TASK_RELATION_COUNT_ROLE = Qt::UserRole + 7;
constexpr int routineHeaderRole = Qt::UserRole + 8;
constexpr int routineChildRole = Qt::UserRole + 9;
constexpr int TASK_PERSON_NAMES_ROLE = Qt::UserRole + 10;
constexpr int TASK_BREADCRUMB_ROLE = Qt::UserRole + 11;
constexpr int TASK_DUE_AT_ROLE = Qt::UserRole + 12;
constexpr int ideaRowRole = Qt::UserRole + 13;
constexpr int ideaPhaseRole = Qt::UserRole + 14;

constexpr int taskCardInset = 24;
constexpr int taskCardMinHeight = 56;
constexpr int taskCardTopPadding = 12;
constexpr int taskCardBottomPadding = 16;
constexpr int routineTaskIndent = 28;
constexpr int taskLineHeight = 22;
constexpr int breadcrumbArrowSize = 8;
constexpr int indicatorIconSize = 14;
constexpr int indicatorIconGap = 4;
constexpr int indicatorGap = 10;
constexpr int personCardGap = 4;
constexpr int personCardPadding = 6;
constexpr int personCardHeight = 18;
constexpr int reminderDueSeconds = 15 * 60;
constexpr qint64 millisecondsPerMinute = 60'000;
constexpr qint64 millisecondsPerHour = 60 * millisecondsPerMinute;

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

QString upcomingPlanningText(const QDateTime &start, const QDateTime &now) {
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
        return minutes == 1 ? QStringLiteral("In 1 Minute")
                            : QStringLiteral("In %1 Minuten").arg(minutes);
    }
    const qint64 hours = remaining / millisecondsPerHour;
    return hours == 1 ? QStringLiteral("In 1 Stunde") : QStringLiteral("In %1 Stunden").arg(hours);
}

struct TaskCardLinks final : QWidget {
    using QWidget::QWidget;

    QWidget *breadcrumb = nullptr;
    QWidget *relationRows = nullptr;
    CalendarEntryLink *planning = nullptr;
    EntryLink *comments = nullptr;
    std::vector<PersonLink *> people;
};

struct TaskCardLine {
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
        const int iconSpace = 24;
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

        const int chipInset = Theme::metric("iconTiny")
            + 3 * Theme::metric("spaceXs") + 2 * Theme::metric("borderWidth");
        const auto chipWidth = [&](const int role) {
            const auto label = index.data(role).toString();
            return label.isEmpty() ? 0
                : qMin(content.width() / 2, detailMetrics.horizontalAdvance(label) + chipInset);
        };
        const int commentWidth = chipWidth(TASK_COMMENT_TEXT_ROLE);
        const int planningWidth = chipWidth(TASK_PLANNING_TEXT_ROLE);
        const int indicatorsWidth = commentWidth + planningWidth
            + (commentWidth > 0 ? indicatorGap : 0) + (planningWidth > 0 ? indicatorGap : 0);
        const int titleAndPeopleWidth = qMax(qMin(content.width(), titleMetrics.horizontalAdvance("…")),
            content.width() - indicatorsWidth);
        const QStringList names = index.data(TASK_PERSON_NAMES_ROLE).toStringList();
        const int nameInset = 2 * personCardPadding + indicatorIconSize + indicatorIconGap;
        const int firstCardSpace = names.isEmpty() ? 0
            : qMin(indicatorGap + nameInset + detailMetrics.horizontalAdvance(names.front()), titleAndPeopleWidth / 2);
        const auto phase = index.data(ideaPhaseRole).toString();
        const int phaseGap = Theme::metric("spaceSm");
        int titleWidth = titleAndPeopleWidth - firstCardSpace;
        if (!phase.isEmpty()) {
            phaseChips.append(ChipStyle::phase(phase));
            titleWidth -= qMin(titleWidth / 2, ChipStyle::preferredWidth(phaseChips, detailMetrics) + phaseGap);
        }
        title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, titleWidth);
        titleRect = QRect(bodyLeft, lineTop, titleWidth, taskLineHeight);
        int indicatorsLeft = bodyLeft + titleMetrics.horizontalAdvance(title);
        if (!phaseChips.isEmpty()) {
            phaseRect = content.adjusted(indicatorsLeft - bodyLeft + (title.isEmpty() ? 0 : phaseGap), 1, 0, -1);
        }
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
                people.emplace_back(x, y, width, personCardHeight);
                if (extraPersonLines == 0) {
                    indicatorsLeft = x + width;
                }
                x += width + personCardGap;
            }
        }
        const int chipHeight = Theme::metric("ratingBadgeHeight");
        const int chipTop = lineTop + (taskLineHeight - chipHeight) / 2;
        const int planningLeft = indicatorsLeft + indicatorGap;
        const int commentLeft = planningLeft + (planningWidth > 0 ? planningWidth + indicatorGap : 0);
        planningRect = QRect(planningLeft, chipTop, planningWidth, chipHeight).intersected(content);
        commentRect = QRect(commentLeft, chipTop, commentWidth, chipHeight).intersected(content);
    }

    QFont titleFont;
    QFont detailFont;
    QStringList details;
    QString status;
    DueDisplay due;
    QString title;
    ChipStyle::Chips phaseChips;
    QRect bounds;
    QRect content;
    QRect breadcrumbRect;
    QRect dueRect;
    QRect statusRect;
    QRect titleRect;
    QRect phaseRect;
    QRect commentRect;
    QRect planningRect;
    int extraPersonLines = 0;
    std::vector<QRect> people;
};

class TaskCardDelegate final : public QStyledItemDelegate {
public:
    explicit TaskCardDelegate(QListWidget *list) : QStyledItemDelegate(list), list(*list) {}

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
        if (links->comments) {
            links->comments->setGeometry(line.commentRect.translated(-origin));
            links->comments->setVisible(line.commentRect.width() >= links->comments->minimumSizeHint().width());
        }
        for (size_t i = 0; i < links->people.size(); ++i) {
            auto *link = links->people[i];
            const auto rect = i < line.people.size() ? line.people[i] : QRect{};
            link->setGeometry(rect.translated(-origin));
            link->setVisible(rect.width() >= link->minimumSizeHint().width());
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
        const auto &icon = index.data(routineHeaderRole).toBool() ? Icons::Routine
            : index.data(ideaRowRole).toBool() ? Icons::Thoughts : Icons::Checklist;
        Icons::get(icon).paint(painter, QRect(line.bounds.left() - 24, line.bounds.top() + 2, 18, 18));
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
        painter->setFont(line.detailFont);
        ChipStyle::paint(*painter, line.phaseChips, detailMetrics, line.phaseRect);

        painter->restore();

        painter->setFont(line.detailFont);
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

private:
    const QListWidget &list;
};

QColor taskStatusColor(const QString &name) {
    if (name == "in_progress") return Theme::color("statusInProgress");
    return {};
}
}

ContextView::ContextView(ApiClient &client, QWidget *parent)
    : ViewTemplate("Aufgaben und Gedanken suchen", {
          {"Neue Aufgabe erstellen", [this] { openCreateTaskDialog(); }, Icons::get(Icons::Add)},
          {"Neuen Gedanken erstellen", [this] { openCreateIdeaDialog(); }, Icons::get(Icons::Thoughts)},
          {"Kontext erstellen", [this] { openContextDialog(std::nullopt); }, Icons::get(Icons::Category)},
      }, parent),
      apiClient(client), navigation(new SidebarNavigation("Kontexte", this)) {
    renderNavigation();
    navigation->selectEntry(ALL_CONTEXTS);
    addSidebar(navigation);

    auto *filters = new QWidget(this);
    auto *controls = new QVBoxLayout(filters);
    controls->setContentsMargins(0, 0, 0, 0);
    const int spacing = Theme::metric("spaceXs");
    controls->setSpacing(spacing);
    auto *statusLabel = new QLabel("Aufgabenstatus", filters);
    controls->addWidget(statusLabel);
    statusFilter = addFilterComboBox(*controls, "Aufgabenstatus");
    statusFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    statusLabel->setBuddy(statusFilter);
    controls->addSpacing(spacing);
    auto *phaseLabel = new QLabel("Gedankenphase", filters);
    controls->addWidget(phaseLabel);
    phaseFilter = addFilterComboBox(*controls, "Gedankenphase");
    phaseFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    phaseLabel->setBuddy(phaseFilter);
    addFilterPanel(filters);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const int horizontal = Theme::metric("spaceXl");
    taskCount = new QLabel(content);
    taskCount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    taskCount->setContentsMargins(horizontal, 0, horizontal, 0);
    taskCount->setForegroundRole(QPalette::PlaceholderText);
    auto countFont = taskCount->font();
    countFont.setPixelSize(Theme::metric("fontCaption"));
    taskCount->setFont(countFont);
    layout->addWidget(taskCount);
    layout->addSpacing(Theme::metric("spaceXs"));

    taskList = new QListWidget(content);
    taskList->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    taskList->setFrameShape(QFrame::NoFrame);
    taskList->setStyleSheet(Theme::style(Theme::flatList));
    taskList->setMouseTracking(true);
    taskList->viewport()->setAttribute(Qt::WA_Hover);
    taskList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    taskList->setResizeMode(QListView::Adjust);
    taskList->setContextMenuPolicy(Qt::CustomContextMenu);
    taskList->setItemDelegate(new TaskCardDelegate(taskList));
    layout->addWidget(taskList, 1);
    addContentWidget(content);

    connect(navigation, &SidebarNavigation::entryChanged, this, [this] {
        taskList->setCurrentRow(-1);
        renderTasks();
        taskList->scrollToTop();
    });
    connect(navigation, &SidebarNavigation::entryMenuRequested, this, &ContextView::showNavigationContextMenu);
    connect(this, &ViewTemplate::searchTextChanged, this, &ContextView::renderTasks);
    connect(statusFilter, &QComboBox::currentIndexChanged, this, &ContextView::renderTasks);
    connect(phaseFilter, &QComboBox::currentIndexChanged, this, &ContextView::renderTasks);
    connect(taskList, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        if (const int id = item->data(routineHeaderRole).toInt()) {
            const auto routine = std::ranges::find(routines, id, &Routine::id);
            if (routine != routines.end()) {
                const Routine selected = *routine;
                showRoutineEditDialog(this, apiClient, selected);
            }
        } else if (item->data(ideaRowRole).toBool()) {
            showIdeaEditDialog(this, apiClient, ideaById(item->data(Qt::UserRole).toInt()));
        } else {
            showTaskEditDialog(this, apiClient, taskById(item->data(Qt::UserRole).toInt()));
        }
    });
    connect(taskList, &QListWidget::customContextMenuRequested, this, &ContextView::showTaskMenu);
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &received) {
                tasks = received;
                updateContextCounts();
                renderTasks();
                if (entryToShow && std::ranges::contains(tasks, *entryToShow, &Task::id)) {
                    QMetaObject::invokeMethod(this, [this, id = *entryToShow] {
                        if (entryToShow == id) {
                            showEntry(id);
                        }
                    }, Qt::QueuedConnection);
                }
            });
    connect(&apiClient, &ApiClient::ideasReceived, this, [this](const std::vector<Idea> &received) {
        ideas = received;
        updateContextCounts();
        renderTasks();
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
    connect(&apiClient, &ApiClient::contextsReceived, this, [this] {
        renderNavigation();
        renderTasks();
    });
    connect(&apiClient, &ApiClient::metadataReceived, this, [this] {
        renderFilters();
        renderTasks();
    });

    renderFilters();
    renderTasks();
}

void ContextView::showContext(const int id) {
    navigation->selectEntry(id);
}

void ContextView::renderNavigation() {
    std::vector<SidebarNavigation::Entry> entries{
        {ALL_CONTEXTS, "Alle", Icons::get(Icons::Category)},
        {WITHOUT_CONTEXT, "Ohne Kontext", Icons::get(Icons::Octagon)},
    };
    for (const Context &context : apiClient.contexts()) {
        entries.push_back({context.id, context.title, context.icon.rendered()});
    }
    navigation->setEntries(entries);
    updateContextCounts();
}

void ContextView::showNavigationContextMenu(const int id, const QPoint &globalPosition) {
    const auto &contexts = apiClient.contexts();
    const auto match = std::ranges::find(contexts, id, &Context::id);
    if (match == contexts.end()) return;

    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Ziel erstellen", this, [this, id] {
        openGoalDialog(id, std::nullopt);
    });
    if (!match->goals.empty()) {
        auto *goalsMenu = menu.addMenu(Icons::get(Icons::Goal), "Ziele");
        for (const Goal &goal : match->goals) {
            QString label = goal.name;
            label.replace("&", "&&");
            const bool completed = goal.completedAt.isValid();
            if (completed) label += " – abgeschlossen";
            auto *goalMenu = goalsMenu->addMenu(label);
            goalMenu->addAction(Icons::get(Icons::Edit), "Ziel bearbeiten", this, [this, goal] {
                openGoalDialog(goal.contextId, goal);
            });
            goalMenu->addAction(completed ? "Ziel erneut öffnen" : "Ziel abschließen",
                                this, [this, goalId = goal.entityId, completed] {
                apiClient.setGoalCompleted(goalId, !completed);
            });
        }
    }
    menu.addSeparator();
    menu.addAction(Icons::get(Icons::Edit), "Kontext bearbeiten", this, [this, context = *match] {
        openContextDialog(context);
    });
    menu.addAction(Icons::get(Icons::Delete), "Kontext löschen", this, [this, id] {
        apiClient.deleteContext(id);
    });
    menu.exec(globalPosition);
}

void ContextView::renderFilters() {
    const QSignalBlocker statusBlocker(statusFilter);
    const QSignalBlocker phaseBlocker(phaseFilter);
    const int selectedStatus = statusFilter->currentData().toInt();
    const int selectedPhase = phaseFilter->currentData().toInt();
    statusFilter->clear();
    statusFilter->addItem("Alle Aufgabenstatus", ALL_FILTER_VALUES);
    for (const MetadataItem &state : apiClient.metadata().systemTaskStates) {
        if (Task::isOpenState(state.id)) {
            statusFilter->addItem(state.displayName.value_or(state.name), state.id);
        }
    }
    statusFilter->setCurrentIndex(qMax(0, statusFilter->findData(selectedStatus)));

    phaseFilter->clear();
    phaseFilter->addItem("Alle Gedankenphasen", ALL_FILTER_VALUES);
    for (const MetadataItem &phase : apiClient.metadata().ideaPhases) {
        phaseFilter->addItem(phase.displayName.value_or(phase.name), phase.id);
    }
    phaseFilter->setCurrentIndex(qMax(0, phaseFilter->findData(selectedPhase)));
}

void ContextView::updateContextCounts() {
    QHash<int, qint64> counts;
    const auto now = QDateTime::currentDateTimeUtc();
    for (const Task &task : tasks) {
        if (!task.isOpen() || (task.routine && !task.routine->isCurrent(now))) {
            continue;
        }
        ++counts[ALL_CONTEXTS];
        if (task.contextIds.empty()) {
            ++counts[WITHOUT_CONTEXT];
        }
        for (const int id : task.contextIds) {
            ++counts[id];
        }
    }
    for (const Idea &idea : ideas) {
        ++counts[ALL_CONTEXTS];
        ++counts[idea.contextId.value_or(WITHOUT_CONTEXT)];
    }
    navigation->setEntryCount(ALL_CONTEXTS, counts.value(ALL_CONTEXTS));
    navigation->setEntryCount(WITHOUT_CONTEXT, counts.value(WITHOUT_CONTEXT));
    for (const Context &context : apiClient.contexts()) {
        navigation->setEntryCount(context.id, counts.value(context.id));
    }
}

void ContextView::renderTasks() {
    const auto now = QDateTime::currentDateTime();
    const QString query = searchText().trimmed();
    const int contextId = navigation->currentId();
    const int statusId = statusFilter->currentData().toInt();
    const int phaseId = phaseFilter->currentData().toInt();
    const auto &contexts = apiClient.contexts();
    const auto &metadata = apiClient.metadata();
    const auto *currentItem = taskList->currentItem();
    const int selectedRoutine = currentItem ? currentItem->data(routineHeaderRole).toInt() : 0;
    const std::optional<int> selectedId = entryToShow ? entryToShow
        : currentItem ? std::optional(currentItem->data(Qt::UserRole).toInt()) : std::nullopt;
    QListWidgetItem *selectedItem = nullptr;
    taskList->clear();
    const auto matchesTask = [&](const Task &task) {
        const bool matchesContext = contextId == ALL_CONTEXTS
            || (contextId == WITHOUT_CONTEXT && task.contextIds.empty())
            || std::ranges::contains(task.contextIds, contextId);
        return task.isOpen() && matchesContext && (statusId == ALL_FILTER_VALUES || task.stateId == statusId);
    };
    QHash<int, const Task *> tasksById;
    for (const Task &task : tasks) {
        if (task.isOpen()) {
            tasksById.insert(task.id, &task);
        }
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
        TaskCardLinks *links = nullptr;
        const auto ensureLinks = [&] {
            if (!links) {
                links = new TaskCardLinks(taskList->viewport());
            }
        };
        auto linkFont = taskList->font();
        linkFont.setPixelSize(Theme::metric("fontCaption"));
        if (const auto entries = taskPlannings.constFind(task.id); entries != taskPlannings.cend()) {
            const auto planning = currentPlanning(entries.value(), now);
            if (const auto *entry = planning.active ? planning.active : planning.upcoming) {
                QString label;
                if (planning.active) {
                    label = entry->endAt
                        ? QStringLiteral("Läuft gerade · bis %1").arg(entry->endAt->toLocalTime().toString("HH:mm 'Uhr'"))
                        : QStringLiteral("Jetzt fällig");
                } else {
                    label = upcomingPlanningText(entry->startAt.toLocalTime(), now);
                    if (planning.upcomingCount > 1) {
                        label.prepend(QStringLiteral("Nächste Planung: "));
                    }
                }
                item->setData(TASK_PLANNING_TEXT_ROLE, label);
                ensureLinks();
                links->planning = new CalendarEntryLink(apiClient, links);
                links->planning->setFont(linkFont);
                links->planning->setEntry(*entry, label);
                links->planning->hide();
            }
        }
        if (!task.comments.empty()) {
            const QString label = task.comments.size() == 1 ? QStringLiteral("1 Kommentar")
                : QStringLiteral("%1 Kommentare").arg(task.comments.size());
            item->setData(TASK_COMMENT_TEXT_ROLE, label);
            details.append(label);
            ensureLinks();
            links->comments = new EntryLink(Icons::get(Icons::Comments), label, EntryLink::Presentation::Chip, links);
            links->comments->setFont(linkFont);
            links->comments->setToolTip(label + " anzeigen");
            connect(links->comments, &QPushButton::clicked, this, [this, id = task.id] {
                TaskLink::showComments(this, apiClient, taskById(id));
            });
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
        const auto startBreadcrumbLevel = [&] {
            if (!breadcrumbLayout) {
                ensureBreadcrumb();
                return;
            }
            auto *separator = new QLabel(links->breadcrumb);
            static const QIcon arrow = Icons::get(Icons::ChevronRight, Theme::color("textSecondary"));
            separator->setPixmap(arrow.pixmap(QSize(breadcrumbArrowSize, breadcrumbArrowSize),
                separator->devicePixelRatioF()));
            breadcrumbLayout->addWidget(separator, 0, Qt::AlignVCenter);
        };
        std::vector<const Goal *> breadcrumbGoals;
        for (const int id : task.contextIds) {
            const auto context = std::ranges::find(contexts, id, &Context::id);
            if (context == contexts.end()) {
                continue;
            }
            const bool firstContext = !breadcrumbLayout;
            ensureBreadcrumb();
            auto *link = new ContextLink(apiClient, *context, links->breadcrumb, firstContext);
            link->setFont(linkFont);
            breadcrumbLayout->addWidget(link);
            details.append("Kontext: " + context->title);
            for (const Goal &goal : context->goals) {
                if (std::ranges::contains(goal.entityIds, task.id)) {
                    breadcrumbGoals.push_back(&goal);
                    details.append("Ziel: " + goal.name);
                }
            }
        }
        if (!breadcrumbGoals.empty()) {
            startBreadcrumbLevel();
            static const QIcon goalIcon = Icons::get(Icons::Goal);
            for (std::size_t index = 0; index < breadcrumbGoals.size(); ++index) {
                if (index > 0) {
                    auto *comma = new QLabel(QStringLiteral(","), links->breadcrumb);
                    comma->setFont(linkFont);
                    breadcrumbLayout->addWidget(comma);
                }
                const Goal &goal = *breadcrumbGoals[index];
                auto *link = new EntryLink(goalIcon, goal.name, EntryLink::Presentation::Compact, links->breadcrumb);
                link->setFont(linkFont);
                connect(link, &QPushButton::clicked, this, [this, contextId = goal.contextId] {
                    emit apiClient.contextOpenRequested(contextId);
                });
                breadcrumbLayout->addWidget(link);
            }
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
        for (const EntityRelation &relation : task.relations) {
            if (relation.targetKind == RelationTargetKind::Person) {
                ensureLinks();
                auto *link = new PersonLink(apiClient, relation.targetId, relation.targetName, links);
                link->hide();
                links->people.push_back(link);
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
        if (!hasMatch && !(titleMatches && contextId == ALL_CONTEXTS && statusId == ALL_FILTER_VALUES)) {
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
        if (!entryToShow && selectedRoutine == routine.id) {
            selectedItem = item;
        }
        std::ranges::sort(current, {}, [](const Task *task) { return task->id; });
        for (const Task *task : current) {
            if (matchesTask(*task) && (titleMatches || task->name.contains(query, Qt::CaseInsensitive))) {
                appendTask(*task);
            }
        }
    }
    const int count = taskList->count();
    for (const Idea &idea : ideas) {
        const bool matchesContext = contextId == ALL_CONTEXTS || idea.contextId.value_or(WITHOUT_CONTEXT) == contextId;
        const bool matchesSearch = idea.title.contains(query, Qt::CaseInsensitive)
            || idea.content.contains(query, Qt::CaseInsensitive);
        const bool matchesPhase = phaseId == ALL_FILTER_VALUES || idea.phaseId == phaseId;
        if (!matchesContext || !matchesSearch || !matchesPhase) {
            continue;
        }
        auto *item = new QListWidgetItem(idea.title, taskList);
        item->setData(Qt::UserRole, idea.id);
        item->setData(ideaRowRole, true);
        QStringList description{QStringLiteral("Gedanke")};
        const auto phase = std::ranges::find(metadata.ideaPhases, idea.phaseId, &MetadataItem::id);
        if (phase != metadata.ideaPhases.end()) {
            item->setData(ideaPhaseRole, phase->name);
            description.append(phase->name);
        }
        item->setData(Qt::AccessibleDescriptionRole, description.join(" · "));
        description.prepend(idea.title);
        description.append(idea.content);
        item->setToolTip(description.join(u'\n'));
        if (selectedId == idea.id) {
            selectedItem = item;
        }
    }
    if (selectedItem) {
        taskList->setCurrentItem(selectedItem);
        taskList->scrollToItem(selectedItem);
        entryToShow.reset();
    }

    taskCount->setText(count == 0 ? QStringLiteral("Keine Aufgaben in der Liste")
        : count == 1 ? QStringLiteral("1 Aufgabe in der Liste")
        : QString("%1 Aufgaben in der Liste").arg(count));
}

const Task &ContextView::taskById(const int id) const {
    return *std::ranges::find(tasks, id, &Task::id);
}

const Idea &ContextView::ideaById(const int id) const {
    return *std::ranges::find(ideas, id, &Idea::id);
}

void ContextView::openCreateTaskDialog() {
    showTaskCreateDialog(this, apiClient, navigation->currentId());
}

void ContextView::openCreateIdeaDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle("Neuen Gedanken erstellen");
    auto *form = new QFormLayout(&dialog);
    auto *title = new QLineEdit(&dialog);
    auto *content = new QPlainTextEdit(&dialog);
    content->setMinimumHeight(180);
    form->addRow("Titel", title);
    form->addRow("Beschreibung", content);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons, 600);
    if (execDialog(dialog) == QDialog::Accepted && !title->text().trimmed().isEmpty()) {
        apiClient.createIdea({.title = title->text().trimmed(), .content = content->toPlainText()});
    }
}

void ContextView::showEntry(const int id) {
    const QSignalBlocker contextBlocker(navigation);
    const QSignalBlocker statusBlocker(statusFilter);
    const QSignalBlocker phaseBlocker(phaseFilter);
    navigation->selectEntry(ALL_CONTEXTS);
    statusFilter->setCurrentIndex(0);
    phaseFilter->setCurrentIndex(0);
    entryToShow = id;
    if (searchText().isEmpty()) {
        renderTasks();
    } else {
        clearSearch();
    }
    taskList->setFocus();
    if (entryToShow) {
        const auto task = std::ranges::find(tasks, id, &Task::id);
        if (task != tasks.end()) {
            entryToShow.reset();
            showTaskEditDialog(this, apiClient, *task);
        }
    }
}

void ContextView::showTaskMenu(const QPoint &position) {
    const auto *item = taskList->itemAt(position);
    if (!item) {
        return;
    }
    const auto globalPosition = taskList->viewport()->mapToGlobal(position);
    if (const int id = item->data(routineHeaderRole).toInt()) {
        const auto routine = std::ranges::find(routines, id, &Routine::id);
        if (routine != routines.end()) {
            showRoutineMenu(this, apiClient, *routine, globalPosition);
        }
        return;
    }
    const int id = item->data(Qt::UserRole).toInt();
    if (item->data(ideaRowRole).toBool()) {
        const Idea idea = ideaById(id);
        QMenu menu(this);
        const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
        const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare anzeigen");
        menu.addSeparator();
        const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
        const auto *selected = menu.exec(globalPosition);
        if (selected == edit) {
            showIdeaEditDialog(this, apiClient, idea);
        } else if (selected == comments) {
            apiClient.getEntityComments(id, *this, [this, id, title = idea.title](std::vector<Comment> entries) {
                showCommentsDialog(this, apiClient, id, "Kommentare – " + title, entries);
            });
        } else if (selected == remove) {
            apiClient.deleteIdea(id);
        }
        return;
    }
    TaskLink::showMenu(this, apiClient, taskById(id), globalPosition);
}

void ContextView::openGoalDialog(const int contextId, std::optional<Goal> goal) {
    QDialog dialog(this);
    dialog.setWindowTitle(goal ? "Ziel bearbeiten" : "Ziel erstellen");
    auto *form = new QFormLayout(&dialog);
    auto *name = new QLineEdit(goal ? goal->name : QString(), &dialog);
    name->setMaxLength(150);
    form->addRow("Name", name);
    auto *description = new QPlainTextEdit(goal ? goal->description : QString(), &dialog);
    form->addRow("Beschreibung", description);

    auto *deadlineRow = new QWidget(&dialog);
    auto *deadlineLayout = new QHBoxLayout(deadlineRow);
    deadlineLayout->setContentsMargins(0, 0, 0, 0);
    const QDateTime initialDeadline = goal ? goal->deadline.startOfDay() : QDateTime();
    auto *deadline = new DateTimeButton("Frist auswählen", initialDeadline, deadlineRow, DateTimeButton::Mode::Date);
    auto *clearDeadline = createRemoveButton(deadlineRow, "Frist entfernen");
    clearDeadline->setEnabled(initialDeadline.isValid());
    connect(clearDeadline, &QToolButton::clicked, deadline, [deadline] { deadline->setDateTime({}); });
    connect(deadline, &DateTimeButton::dateTimeChanged, clearDeadline, [deadline, clearDeadline] {
        clearDeadline->setEnabled(deadline->dateTime().isValid());
    });
    deadlineLayout->addWidget(deadline, 1);
    deadlineLayout->addWidget(clearDeadline);
    deadlineRow->setFocusProxy(deadline);
    form->addRow("Frist", deadlineRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(goal ? "Speichern" : "Erstellen");
    save->setEnabled(!name->text().trimmed().isEmpty());
    connect(name, &QLineEdit::textChanged, save, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);

    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }
    if (goal) {
        apiClient.updateGoal(goal->entityId, name->text().trimmed(), description->toPlainText(), deadline->dateTime().date());
    } else {
        apiClient.createGoal(contextId, name->text().trimmed(), description->toPlainText(), deadline->dateTime().date());
    }
}

void ContextView::openContextDialog(std::optional<Context> context) {
    QDialog dialog(this);
    dialog.setWindowTitle(context ? "Kontext bearbeiten" : "Kontext erstellen");
    auto *form = new QFormLayout(&dialog);
    auto *title = new QLineEdit(context ? context->title : QString(), &dialog);
    title->setMaxLength(150);
    form->addRow("Titel", title);

    auto *icon = new IconAppearanceEditor(apiClient, context ? context->icon : IconAppearance{}, &dialog);
    form->addRow("Icon", icon);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(context ? "Speichern" : "Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);

    if (execDialog(dialog) != QDialog::Accepted || title->text().trimmed().isEmpty()) {
        return;
    }
    if (context) {
        apiClient.updateContext(context->id, title->text().trimmed(), icon->appearance());
    } else {
        apiClient.createContext(title->text().trimmed(), icon->appearance());
    }
}
