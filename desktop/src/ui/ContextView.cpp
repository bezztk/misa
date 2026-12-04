#include "ContextView.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "PursuitUi.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"

#include <QBuffer>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QStyledItemDelegate>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace {
constexpr int NAVIGATION_WIDTH = 240;
constexpr int WITHOUT_CONTEXT = 0;
const QString WITHOUT_CONTEXT_TITLE = QStringLiteral("Ohne Kontext");
constexpr int CONTEXT_HEADER_HEIGHT = 64;
constexpr int GOAL_HEADER_HEIGHT = 48;
constexpr int MENU_SIZE = 28;
constexpr int CONTEXT_ARROW_SIZE = 24;

QColor contrastingTextColor(const QColor &background) {
    const auto linear = [](const qreal channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(background.redF())
                          + 0.7152 * linear(background.greenF())
                          + 0.0722 * linear(background.blueF());
    return luminance > 0.179 ? Qt::black : Qt::white;
}

class ContextNavigationDelegate final : public QStyledItemDelegate {
public:
    explicit ContextNavigationDelegate(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        auto item = option;
        initStyleOption(&item, index);
        if (item.backgroundBrush.style() != Qt::NoBrush) {
            painter->fillRect(item.rect, item.backgroundBrush);
        }
        item.backgroundBrush = Qt::NoBrush;
        item.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus | QStyle::State_MouseOver);
        const int inset = Theme::metric("spaceSm");
        item.rect.adjust(inset, 0, -inset, 0);
        list.style()->drawControl(QStyle::CE_ItemViewItem, &item, painter, &list);
    }

private:
    QListWidget &list;
};

class ContextSectionTitle final : public QLabel {
public:
    ContextSectionTitle(QString title, const int fontSize, const QFont::Weight weight, QWidget *parent)
        : QLabel(parent), title(std::move(title)) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto titleFont = font();
        titleFont.setPixelSize(fontSize);
        titleFont.setWeight(weight);
        setFont(titleFont);
        setText(this->title);
        setToolTip(this->title);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        setText(fontMetrics().elidedText(title, Qt::ElideRight, contentsRect().width()));
    }

private:
    QString title;
};

class ContextEntryButton final : public QPushButton {
public:
    ContextEntryButton(const QIcon &icon, const QString &title, QWidget *parent)
        : QPushButton(icon, QString(title).replace('&', "&&"), parent) {
        setAccessibleName(title);
        setToolTip(title);
        setIconSize(Theme::iconSize("iconStandard"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOptionButton option;
        initStyleOption(&option);
        const QRect content = style()->subElementRect(QStyle::SE_PushButtonContents, &option, this);
        const int textWidth = qMax(0, content.width() - option.iconSize.width() - Theme::metric("spaceXs"));
        option.text = option.fontMetrics.elidedText(option.text, Qt::ElideRight, textWidth, Qt::TextShowMnemonic);
        QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
    }
};

QString pursuitTooltip(const std::vector<PursuitGoalDisplay> &pursuits) {
    const QString completedColor = Theme::color("statusCompleted").name();
    const QString targetColor = Theme::color("pursuitTarget").name();
    const QString currentColor = Theme::color("textSecondary").name();
    const QString mutedColor = Theme::color("textDisabled").name();
    const auto cell = [](const QString &text, const QString &color) {
        return QStringLiteral("<td style='color:%1'><nobr>%2</nobr></td>").arg(color, text.toHtmlEscaped());
    };
    QString tooltip = QStringLiteral("<table cellspacing='%1' style='font-size:%2px'>")
        .arg(Theme::metric("spaceXs")).arg(Theme::metric("fontCaption"));
    for (const auto &pursuit : pursuits) {
        tooltip += QStringLiteral("<tr>");
        tooltip += pursuit.reached ? cell(QStringLiteral("✓"), completedColor) : QStringLiteral("<td></td>");
        tooltip += cell(pursuit.label, mutedColor);
        if (pursuit.reached) {
            tooltip += QStringLiteral("<td colspan='3' style='color:%1'><nobr>%2</nobr></td>")
                .arg(completedColor, pursuit.target.toHtmlEscaped());
        } else {
            tooltip += cell(pursuit.current, currentColor);
            tooltip += cell(QStringLiteral("→"), mutedColor);
            tooltip += cell(pursuit.target, targetColor);
        }
        tooltip += QStringLiteral("</tr>");
    }
    return tooltip + QStringLiteral("</table>");
}

class EntryActionsButton final : public QToolButton {
public:
    explicit EntryActionsButton(QWidget *row) : QToolButton(row) {
        setFocusPolicy(Qt::TabFocus);
        row->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
            update();
        }
        return QToolButton::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *event) override {
        if (parentWidget()->underMouse() || hasFocus() || (menu() && menu()->isVisible())) {
            QToolButton::paintEvent(event);
        }
    }
};

QIcon contextArrow(const bool expanded, const qreal pixelRatio) {
    const int pixelSize = qRound(CONTEXT_ARROW_SIZE * pixelRatio);
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.setDevicePixelRatio(pixelRatio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Theme::color("textPrimary"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF points[] = {{5, expanded ? 15.0 : 9.0}, {12, expanded ? 9.0 : 15.0}, {19, expanded ? 15.0 : 9.0}};
    painter.drawPolyline(points, 3);
    painter.end();
    return QIcon(pixmap);
}

void updateExpansionButton(QToolButton &button, const QString &title, const bool open) {
    button.setIcon(contextArrow(open, button.devicePixelRatioF()));
    const QString action = open ? "Einklappen" : "Ausklappen";
    button.setToolTip(action);
    button.setAccessibleName(title + " " + action.toLower());
}

QString goalDeadlineText(const QDate &deadline, const bool completed) {
    const QString date = "Frist " + germanUiLocale().toString(deadline, "dd.MM.yyyy");
    if (completed) {
        return date;
    }

    const QDate today = QDate::currentDate();
    const qint64 days = today.daysTo(deadline);
    if (days < 0) {
        return date + (days == -1 ? QStringLiteral(" (Seit 1 Tag überfällig)")
                                  : QString(" (Seit %1 Tagen überfällig)").arg(-days));
    }
    if (days == 0) {
        return date + " (Heute fällig)";
    }
    if (deadline < today.addMonths(3)) {
        return date + (days == 1 ? QStringLiteral(" (Noch 1 Tag)") : QString(" (Noch %1 Tage)").arg(days));
    }

    int months = (deadline.year() - today.year()) * 12 + deadline.month() - today.month();
    if (today.addMonths(months) > deadline) {
        --months;
    }
    return date + QString(" (Noch %1 Monate)").arg(months);
}

QLabel *addDetailLabel(QVBoxLayout &layout, const QString &text) {
    auto *label = new QLabel(text, layout.parentWidget());
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    layout.addWidget(label);
    return label;
}

QMenu *addActionsMenu(
    QHBoxLayout &layout, const QString &tooltip, const QString &name, const bool revealOnHover = false
) {
    QToolButton *button = revealOnHover ? new EntryActionsButton(layout.parentWidget())
                                      : new QToolButton(layout.parentWidget());
    button->setIcon(Icons::get(Icons::Options));
    button->setIconSize(Theme::iconSize("iconAction"));
    button->setAccessibleName(name);
    button->setToolTip(tooltip);
    button->setFixedSize(MENU_SIZE, MENU_SIZE);
    button->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(button);
    button->setMenu(menu);
    if (revealOnHover) {
        QObject::connect(menu, &QMenu::aboutToShow, button, [button] { button->update(); });
        QObject::connect(menu, &QMenu::aboutToHide, button, [button] { button->update(); });
    }
    layout.addWidget(button);
    return menu;
}

QVBoxLayout &addEntriesLayout(QVBoxLayout &section) {
    auto *entries = new QWidget(section.parentWidget());
    auto *layout = new QVBoxLayout(entries);
    const int horizontalInset = Theme::metric("spaceLg");
    const int verticalInset = Theme::metric("spaceSm");
    layout->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
    layout->setSpacing(verticalInset);
    section.addWidget(entries);
    return *layout;
}

QHBoxLayout &addEntryRow(QVBoxLayout &section, const int spacing) {
    auto *row = new QWidget(section.parentWidget());
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(spacing);
    section.addWidget(row);
    return *layout;
}
}

ContextView::ContextView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), navigation(new QListWidget(this)), scroll(new QScrollArea(this)) {
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    navigation->setAccessibleName("Kontexte");
    navigation->setFixedWidth(NAVIGATION_WIDTH);
    auto navigationFont = navigation->font();
    navigationFont.setPixelSize(Theme::metric("fontTitle"));
    navigation->setFont(navigationFont);
    navigation->setIconSize(Theme::iconSize("iconStandard"));
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setStyleSheet(Theme::style(R"(
        QListWidget {
            background: transparent;
            border: none;
            border-right: ${borderWidth}px solid ${borderSubtle};
            outline: 0;
            padding: 0;
        }
    )"));
    navigation->setItemDelegate(new ContextNavigationDelegate(*navigation));
    navigation->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(navigation);

    scroll->setAccessibleName("Kontextinhalt");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget;
    content->setStyleSheet(Theme::style(Theme::contextSections));
    contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    contentLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll, 1);

    connect(navigation, &QListWidget::currentItemChanged, this, [this] {
        scroll->verticalScrollBar()->setValue(0);
        renderContent();
    });
    connect(navigation, &QListWidget::customContextMenuRequested, this, &ContextView::showNavigationContextMenu);
    connect(&apiClient, &ApiClient::contextsReceived, this, &ContextView::renderNavigation);
    connect(&apiClient, &ApiClient::contextsChanged, this, [this] { this->apiClient.getDomainTree(); });
    connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &received) {
        tasks.clear();
        std::ranges::copy_if(received, std::back_inserter(tasks), [](const Task &task) {
            return !task.routine;
        });
        renderContent();
    });
    connect(&apiClient, &ApiClient::ideasReceived, this, [this](const std::vector<Idea> &received) {
        ideas = received;
        renderContent();
    });
    connect(&apiClient, &ApiClient::domainTreeReceived, this,
            [this](const std::vector<MetadataItem> &, const std::vector<DomainNode> &received) {
                domainNodes = received;
                renderContent();
            });
    connect(&apiClient, &ApiClient::metadataReceived, this, &ContextView::renderContent);
    connect(&apiClient, &ApiClient::domainNodeCreated, this, [this](const DomainNode &node) {
        domainNodes.push_back(node);
        renderContent();
    });

    const auto updateNode = [this](const int id, const auto &change) {
        const auto node = std::ranges::find(domainNodes, id, &DomainNode::id);
        if (node != domainNodes.end()) {
            change(*node);
            renderContent();
        }
    };
    connect(&apiClient, &ApiClient::domainNodeFieldUpdated, this,
            [updateNode](const int id, const DomainNodeField field, const QJsonValue &value) {
                updateNode(id, [field, &value](DomainNode &node) {
                    const auto lookupId = value.isDouble() ? std::optional(value.toInt()) : std::nullopt;
                    switch (field) {
                        case DomainNodeField::Name: node.name = value.toString(); break;
                        case DomainNodeField::KnowledgeLevelId: node.knowledgeLevelId = lookupId; break;
                        case DomainNodeField::CompletenessLevelId: node.completenessLevelId = lookupId; break;
                        case DomainNodeField::FlashcardStatusId: node.flashcardStatusId = lookupId; break;
                        case DomainNodeField::VerificationStatusId: node.verificationStatusId = lookupId; break;
                        case DomainNodeField::VerificationLevelId: node.verificationLevelId = lookupId; break;
                    }
                });
            });
    connect(&apiClient, &ApiClient::documentDeleted, this, [updateNode](const int id) {
        updateNode(id, [](DomainNode &node) {
            node.completenessLevelId.reset();
            node.flashcardStatusId.reset();
            node.verificationStatusId.reset();
            node.verificationLevelId.reset();
        });
    });
    connect(&apiClient, &ApiClient::domainNodeContextUpdated, this,
            [updateNode](const int id, const std::optional<int> contextId) {
                updateNode(id, [contextId](DomainNode &node) { node.contextId = contextId; });
            });
    connect(&apiClient, &ApiClient::pursuitUpdated, this,
            [updateNode](const int id, const PursuitGoals &goals) {
                updateNode(id, [&goals](DomainNode &node) { node.pursuit = goals; });
            });
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, [this](const int id) {
        std::vector removedIds{id};
        for (std::size_t index = 0; index < removedIds.size(); ++index) {
            const int parentId = removedIds[index];
            for (const DomainNode &node : domainNodes) {
                if (node.parentId == parentId) {
                    removedIds.push_back(node.id);
                }
            }
        }
        std::erase_if(domainNodes, [&removedIds](const DomainNode &node) {
            return std::ranges::contains(removedIds, node.id);
        });
        renderContent();
    });
    const auto refreshCounts = [this] { this->apiClient.getContexts(); };
    connect(&apiClient, &ApiClient::taskCreated, this, refreshCounts);
    connect(&apiClient, &ApiClient::taskUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::taskDeleted, this, refreshCounts);
    connect(&apiClient, &ApiClient::ideaUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::ideaDeleted, this, refreshCounts);
    connect(&apiClient, &ApiClient::domainNodeContextUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, refreshCounts);
    renderNavigation();
    apiClient.getContexts();
    apiClient.getTasks();
    apiClient.getDomainTree();
    apiClient.getIdeas();
}

void ContextView::openCreateDialog() {
    openContextDialog(std::nullopt);
}

void ContextView::showContext(const int id) {
    for (int row = 0; row < navigation->count(); ++row) {
        auto *item = navigation->item(row);
        if (item->data(Qt::UserRole).toInt() == id) {
            navigation->setCurrentItem(item);
            navigation->scrollToItem(item);
            return;
        }
    }
}

void ContextView::renderNavigation() {
    const auto *current = navigation->currentItem();
    const int selectedId = current ? current->data(Qt::UserRole).toInt() : WITHOUT_CONTEXT;
    const int scrollPosition = navigation->verticalScrollBar()->value();
    const QSignalBlocker blocker(navigation);
    navigation->clear();

    const auto addItem = [this](const QString &title, const int id, const QIcon &icon, const QColor &background) {
        auto *item = new QListWidgetItem(icon, title, navigation);
        item->setData(Qt::UserRole, id);
        item->setSizeHint(QSize(0, Theme::metric("navigationCardHeight")));
        item->setToolTip(title);
        if (background.isValid()) {
            item->setBackground(QBrush(background));
            item->setForeground(QBrush(contrastingTextColor(background)));
        }
        return item;
    };
    auto *selected = addItem(WITHOUT_CONTEXT_TITLE, WITHOUT_CONTEXT, {}, {});
    for (const Context &context : apiClient.contexts()) {
        auto *item = addItem(context.title, context.id, contextIcon(context.icon), context.color);
        if (context.id == selectedId) {
            selected = item;
        }
    }

    navigation->setCurrentItem(selected);
    navigation->doItemsLayout();
    if (selected->data(Qt::UserRole).toInt() == selectedId) {
        navigation->verticalScrollBar()->setValue(scrollPosition);
    } else {
        navigation->scrollToTop();
        scroll->verticalScrollBar()->setValue(0);
    }
    renderContent();
}

void ContextView::showNavigationContextMenu(const QPoint &position) {
    const auto *item = navigation->itemAt(position);
    if (!item) {
        return;
    }
    const int id = item->data(Qt::UserRole).toInt();
    const auto &contexts = apiClient.contexts();
    const auto match = std::ranges::find(contexts, id, &Context::id);
    const auto context = match != contexts.end() ? std::optional(*match) : std::nullopt;

    QMenu menu(this);
    const auto *createGoal = menu.addAction(Icons::get(Icons::Add), "Ziel erstellen");
    auto *showCompleted = menu.addAction("Abgeschlossene Ziele anzeigen");
    showCompleted->setCheckable(true);
    showCompleted->setChecked(showCompletedGoals.contains(id));
    menu.addSeparator();
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    if (!context) {
        for (auto *action : menu.actions()) {
            action->setEnabled(false);
        }
    }

    const auto *action = menu.exec(navigation->viewport()->mapToGlobal(position));
    if (action == createGoal) {
        openGoalDialog(id, std::nullopt);
    } else if (action == showCompleted) {
        if (showCompleted->isChecked()) {
            showCompletedGoals.insert(id);
        } else {
            showCompletedGoals.remove(id);
        }
        renderContent();
    } else if (action == edit) {
        openContextDialog(context);
    } else if (action == remove) {
        apiClient.deleteContext(id);
    }
}

void ContextView::renderContent() {
    const int scrollPosition = scroll->verticalScrollBar()->value();
    while (QLayoutItem *item = contentLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    const auto *current = navigation->currentItem();
    const int id = current ? current->data(Qt::UserRole).toInt() : WITHOUT_CONTEXT;
    const auto &contexts = apiClient.contexts();
    const auto selected = std::ranges::find(contexts, id, &Context::id);
    const Context *context = selected != contexts.end() ? &*selected : nullptr;
    addContextHeader(context);
    populateDetails(*contentLayout, context);
    contentLayout->activate();
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void ContextView::addContextHeader(const Context *context) {
    const QString title = context ? context->title : WITHOUT_CONTEXT_TITLE;
    auto *header = new QFrame(contentLayout->parentWidget());
    header->setObjectName("contextHeader");
    header->setAccessibleName(title);
    header->setMinimumHeight(CONTEXT_HEADER_HEIGHT);
    if (context && context->color.isValid()) {
        header->setStyleSheet(QStringLiteral("QFrame#contextHeader { background: %1; } QLabel { color: %2; }")
            .arg(context->color.name(), contrastingTextColor(context->color).name()));
    }
    auto *headerLayout = new QHBoxLayout(header);
    const int inset = Theme::metric("spaceLg");
    const int verticalInset = Theme::metric("spaceSm");
    headerLayout->setContentsMargins(inset, verticalInset, inset, verticalInset);
    headerLayout->setSpacing(Theme::metric("spaceSm"));
    if (context) {
        const QIcon contextImage = contextIcon(context->icon);
        if (!contextImage.isNull()) {
            auto *icon = new QLabel(header);
            icon->setPixmap(contextImage.pixmap(Theme::iconSize("iconNavigation"), header->devicePixelRatioF()));
            headerLayout->addWidget(icon, 0, Qt::AlignVCenter);
        }
    }
    headerLayout->addWidget(new ContextSectionTitle(
        title, Theme::metric("fontHeading"), Theme::fontWeight("fontWeightEmphasis"), header), 1);

    if (context) {
        const QString countText = context->entityCount == 1
            ? "1 verknüpfter Eintrag"
            : QString("%1 verknüpfte Einträge").arg(context->entityCount);
        auto *count = new QLabel(countText, header);
        count->setObjectName("contextHeaderDetail");
        headerLayout->addWidget(count, 0, Qt::AlignRight | Qt::AlignVCenter);
    }
    contentLayout->addWidget(header);
}

void ContextView::populateDetails(QVBoxLayout &layout, const Context *context) {
    auto &entries = addEntriesLayout(layout);
    populateEntries(entries, context, nullptr);
    if (entries.count() == 0) {
        addDetailLabel(entries, context ? "Keine direkt zugeordneten Elemente" : "Keine offenen Elemente")
            ->setForegroundRole(QPalette::PlaceholderText);
    }
    if (!context) {
        return;
    }

    for (const Goal &goal : context->goals) {
        if (!goal.completedAt.isValid()) {
            addGoal(layout, *context, goal);
        }
    }
    if (showCompletedGoals.contains(context->id)) {
        for (const Goal &goal : context->goals) {
            if (goal.completedAt.isValid()) {
                addGoal(layout, *context, goal);
            }
        }
    }
}

void ContextView::addGoal(QVBoxLayout &layout, const Context &context, const Goal &goal) {
    auto *header = new QFrame(layout.parentWidget());
    header->setObjectName("contextGoalHeader");
    header->setMinimumHeight(GOAL_HEADER_HEIGHT);
    auto *headerLayout = new QVBoxLayout(header);
    const int inset = Theme::metric("spaceLg");
    const int spacing = Theme::metric("spaceSm");
    headerLayout->setContentsMargins(inset, spacing, inset, spacing);
    headerLayout->setSpacing(Theme::metric("spaceTight"));
    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(spacing);
    headerLayout->addLayout(titleRow);
    auto *toggle = new QToolButton(header);
    const int toggleSize = Theme::metric("spaceXl");
    toggle->setCheckable(true);
    toggle->setFixedSize(toggleSize, toggleSize);
    toggle->setIconSize(Theme::iconSize("iconSmall"));
    toggle->setCursor(Qt::PointingHandCursor);
    titleRow->addWidget(toggle);
    static const QIcon goalIcon = Icons::get(Icons::Goal);
    auto *icon = new QLabel(header);
    icon->setPixmap(goalIcon.pixmap(Theme::iconSize("iconAction"), header->devicePixelRatioF()));
    titleRow->addWidget(icon, 0, Qt::AlignVCenter);
    titleRow->addWidget(new ContextSectionTitle(
        goal.name, Theme::metric("fontSection"), Theme::fontWeight("fontWeightEmphasis"), header), 1);

    const bool completed = goal.completedAt.isValid();
    if (goal.deadline.isValid()) {
        auto *deadline = new QLabel(goalDeadlineText(goal.deadline, completed), header);
        deadline->setObjectName("contextGoalDeadline");
        titleRow->addWidget(deadline);
    }
    if (completed) {
        auto *status = new QLabel("Abgeschlossen", header);
        status->setObjectName("contextHeaderDetail");
        titleRow->addWidget(status);
    }
    auto *menu = addActionsMenu(*titleRow, "Zielaktionen", "Aktionen für " + goal.name);
    auto *edit = menu->addAction(Icons::get(Icons::Edit), "Ziel bearbeiten");
    connect(edit, &QAction::triggered, this, [this, goal] { openGoalDialog(goal.contextId, goal); });
    auto *completion = menu->addAction(completed ? "Ziel erneut öffnen" : "Ziel abschließen");
    connect(completion, &QAction::triggered, this, [this, id = goal.entityId, completed] {
        apiClient.setGoalCompleted(id, !completed);
    });
    if (!goal.description.isEmpty()) {
        addDetailLabel(*headerLayout, goal.description)->setObjectName("contextGoalDescription");
    }
    layout.addWidget(header);

    auto &entries = addEntriesLayout(layout);
    populateEntries(entries, &context, &goal);
    if (entries.count() == 0) {
        addDetailLabel(entries, "Keine zugeordneten Elemente")->setForegroundRole(QPalette::PlaceholderText);
    }

    const auto applyExpansion = [toggle, entriesWidget = entries.parentWidget(), title = goal.name](const bool open) {
        updateExpansionButton(*toggle, title, open);
        entriesWidget->setVisible(open);
    };
    const bool open = !collapsedGoals.contains(goal.entityId);
    toggle->setChecked(open);
    applyExpansion(open);
    connect(toggle, &QToolButton::toggled, header, [this, id = goal.entityId, applyExpansion](const bool open) {
        if (open) {
            collapsedGoals.remove(id);
        } else {
            collapsedGoals.insert(id);
        }
        applyExpansion(open);
    });
}

void ContextView::populateEntries(QVBoxLayout &layout, const Context *context, const Goal *goal) {
    const auto matchesContext = [context](const std::optional<int> contextId) {
        return context ? contextId == context->id : !contextId;
    };
    const auto taskMatchesContext = [this, context, &matchesContext](const Task &task) {
        if (task.domainNodeId) {
            const auto node = std::ranges::find(domainNodes, *task.domainNodeId, &DomainNode::id);
            return node != domainNodes.end() && matchesContext(node->contextId);
        }
        return context ? std::ranges::contains(task.contextIds, context->id) : task.contextIds.empty();
    };
    const auto hasActiveGoal = [context](const int id) {
        return context && std::ranges::any_of(context->goals, [id](const Goal &candidate) {
            return !candidate.completedAt.isValid() && std::ranges::contains(candidate.entityIds, id);
        });
    };
    const auto showsEntry = [goal, &hasActiveGoal](const int id, const bool inContext) {
        if (goal) {
            return (inContext || goal->completedAt.isValid()) && std::ranges::contains(goal->entityIds, id);
        }
        return inContext && !hasActiveGoal(id);
    };
    const auto addTask = [this, context](QVBoxLayout &section, const Task &task, const bool inContext) {
        auto &row = addEntryRow(section, Theme::metric("spaceSm"));
        static const QIcon taskIcon = Icons::get(Icons::Checklist);
        auto *button = new ContextEntryButton(taskIcon, task.name, row.parentWidget());
        button->setObjectName("contextTaskLink");
        row.addWidget(button, 1);
        connect(button, &QPushButton::clicked, this, [this, id = task.id] { emit openTaskRequested(id); });
        if (context) {
            addGoalActions(row, *context, task.id, task.name, inContext);
        }
    };

    std::vector<const DomainNode *> nodes;
    QHash<int, std::vector<const Task *>> nestedTasks;
    for (const DomainNode &node : domainNodes) {
        if (showsEntry(node.id, matchesContext(node.contextId))) {
            nodes.push_back(&node);
            nestedTasks.insert(node.id, {});
        }
    }

    for (const Idea &idea : ideas) {
        const bool inContext = matchesContext(idea.contextId);
        if ((!context && idea.stateId != 1) || !showsEntry(idea.id, inContext)) {
            continue;
        }
        auto &row = addEntryRow(layout, Theme::metric("spaceSm"));
        static const QIcon ideaIcon = Icons::get(Icons::Thoughts);
        auto *title = new ContextEntryButton(ideaIcon, idea.title, row.parentWidget());
        title->setObjectName("contextIdeaLink");
        row.addWidget(title, 1);
        connect(title, &QPushButton::clicked, this, [this, id = idea.id] { emit openIdeaRequested(id); });
        if (context) {
            addGoalActions(row, *context, idea.id, idea.title, inContext);
        }
    }

    for (const Task &task : tasks) {
        if (task.domainNodeId) {
            const auto parent = nestedTasks.find(*task.domainNodeId);
            if (parent != nestedTasks.end()) {
                parent.value().push_back(&task);
                continue;
            }
            if (!goal) {
                continue;
            }
        }
        const bool inContext = taskMatchesContext(task);
        if ((!context && !task.isOpen()) || !showsEntry(task.id, inContext)) {
            continue;
        }
        addTask(layout, task, inContext);
    }

    if (!context) {
        std::erase_if(nodes, [&nestedTasks](const DomainNode *node) {
            return node->pursuit == PursuitGoals{} && !std::ranges::any_of(nestedTasks[node->id], &Task::isOpen);
        });
    }
    for (const DomainNode *entry : nodes) {
        const DomainNode &node = *entry;
        const bool inContext = matchesContext(node.contextId);
        auto *nodeWidget = new QFrame(layout.parentWidget());
        nodeWidget->setObjectName("contextNode");
        auto *nodeLayout = new QVBoxLayout(nodeWidget);
        const int inset = Theme::metric("spaceXs");
        nodeLayout->setContentsMargins(inset, inset, inset, inset);
        nodeLayout->setSpacing(inset);

        auto &row = addEntryRow(*nodeLayout, inset);
        static const QIcon nodeIcon = Icons::get(Icons::QuillPen);
        auto *title = new ContextEntryButton(nodeIcon, node.name, row.parentWidget());
        title->setObjectName("contextNodeLink");
        row.addWidget(title, 1);
        if (context) {
            addGoalActions(row, *context, node.id, node.name, inContext);
        }
        connect(title, &QPushButton::clicked, this, [this, id = node.id, name = node.name] {
            emit openDomainNodeRequested(id, name);
        });
        layout.addWidget(nodeWidget);

        std::vector<const Task *> visibleTasks;
        for (const Task *task : nestedTasks[node.id]) {
            const bool linkedToDisplayedGoal = goal && showsEntry(task->id, inContext);
            const bool followsNode = task->isOpen() && (!inContext || !hasActiveGoal(task->id));
            if (linkedToDisplayedGoal || followsNode) {
                visibleTasks.push_back(task);
            }
        }

        const auto pursuits = pursuitGoalValues(node, apiClient.metadata());
        if (!pursuits.empty()) {
            const auto reached = std::ranges::count(pursuits, true, &PursuitGoalDisplay::reached);
            const auto total = std::ssize(pursuits);
            auto *progress = new QLabel(QStringLiteral("%1/%2").arg(reached).arg(total), row.parentWidget());
            progress->setObjectName("contextPursuitProgress");
            progress->setProperty("completed", reached == total);
            progress->setAlignment(Qt::AlignCenter);
            progress->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
            progress->setAccessibleName(QStringLiteral("%1 von %2 Bestrebungen erfüllt").arg(reached).arg(total));
            progress->setToolTip(pursuitTooltip(pursuits));
            row.addWidget(progress);
        }

        const int toggleSize = Theme::metric("spaceXl");
        if (visibleTasks.empty()) {
            row.insertSpacing(0, toggleSize + row.spacing());
            continue;
        }

        auto *toggle = new QToolButton(row.parentWidget());
        toggle->setCheckable(true);
        toggle->setFixedSize(toggleSize, toggleSize);
        toggle->setIconSize(Theme::iconSize("iconSmall"));
        toggle->setCursor(Qt::PointingHandCursor);
        row.insertWidget(0, toggle);

        auto *taskSection = new QWidget(nodeWidget);
        nodeLayout->addWidget(taskSection);
        auto *taskList = new QVBoxLayout(taskSection);
        taskList->setContentsMargins(toggleSize + row.spacing() + Theme::metric("spaceMd"), 0, 0, 0);
        taskList->setSpacing(Theme::metric("spaceTight"));
        for (const Task *task : visibleTasks) {
            addTask(*taskList, *task, inContext);
        }

        const std::pair placement{goal ? goal->entityId : 0, node.id};
        const auto applyExpansion = [toggle, taskSection, title = node.name](const bool open) {
            updateExpansionButton(*toggle, title, open);
            taskSection->setVisible(open);
        };
        const bool open = !collapsedNotes.contains(placement);
        toggle->setChecked(open);
        applyExpansion(open);
        connect(toggle, &QToolButton::toggled, nodeWidget, [this, placement, applyExpansion](const bool open) {
            if (open) {
                collapsedNotes.remove(placement);
            } else {
                collapsedNotes.insert(placement);
            }
            applyExpansion(open);
        });
    }
}

void ContextView::addGoalActions(
    QHBoxLayout &row, const Context &context, const int entityId, const QString &name, const bool inContext
) {
    QMenu *menu = nullptr;
    for (const Goal &goal : context.goals) {
        const bool completed = goal.completedAt.isValid();
        const bool linked = std::ranges::contains(goal.entityIds, entityId);
        if ((!inContext && !linked) || (completed && !showCompletedGoals.contains(context.id))) {
            continue;
        }
        if (!menu) {
            menu = addActionsMenu(row, "Zielverknüpfungen", "Zielverknüpfungen für " + name, true);
        }
        QString label = QString(goal.name).replace('&', "&&");
        if (completed) {
            label += " (abgeschlossen)";
        }
        auto *action = menu->addAction(label);
        action->setCheckable(true);
        action->setChecked(linked);
        connect(action, &QAction::triggered, this, [this, action, entityId, goalId = goal.entityId, linked] {
            action->setChecked(linked);
            apiClient.setGoalEntityLinked(goalId, entityId, !linked);
        });
    }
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

    QByteArray icon = context ? context->icon : QByteArray();
    auto *iconRow = new QHBoxLayout;
    auto *selectIcon = new QPushButton(&dialog);
    auto *removeIcon = createRemoveButton(&dialog, "Icon entfernen");
    iconRow->addWidget(selectIcon, 1);
    iconRow->addWidget(removeIcon);
    form->addRow("Icon", iconRow);

    const auto updateIcon = [&] {
        selectIcon->setText(icon.isEmpty() ? "Icon auswählen" : "Icon ändern");
        selectIcon->setIcon(contextIcon(icon));
        removeIcon->setEnabled(!icon.isEmpty());
    };
    connect(selectIcon, &QPushButton::clicked, &dialog, [&] {
        const QString file = showOpenFileDialog(
            &dialog, "Icon auswählen", {}, "PNG-Bilder (*.png)"
        );
        if (file.isEmpty()) {
            return;
        }
        const QPixmap selected(file, "PNG");
        if (!selected.isNull()) {
            icon.clear();
            QBuffer png(&icon);
            png.open(QIODevice::WriteOnly);
            selected.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&png, "PNG");
            updateIcon();
        }
    });
    connect(removeIcon, &QToolButton::clicked, &dialog, [&] {
        icon.clear();
        updateIcon();
    });
    updateIcon();

    QColor color = context ? context->color : QColor();
    auto *colorRow = new QHBoxLayout;
    auto *selectColor = new QPushButton(&dialog);
    auto *removeColor = createRemoveButton(&dialog, "Hintergrundfarbe entfernen");
    colorRow->addWidget(selectColor, 1);
    colorRow->addWidget(removeColor);
    form->addRow("Hintergrund", colorRow);

    const auto updateColor = [&] {
        selectColor->setText(color.isValid() ? color.name().toUpper() : "Farbe auswählen");
        QPixmap swatch;
        if (color.isValid()) {
            swatch = QPixmap(16, 16);
            swatch.fill(color);
        }
        selectColor->setIcon(QIcon(swatch));
        removeColor->setEnabled(color.isValid());
    };
    connect(selectColor, &QPushButton::clicked, &dialog, [&] {
        const QColor initial = color.isValid() ? color : Theme::color("accent");
        const QColor selected = QColorDialog::getColor(initial, &dialog, "Hintergrundfarbe");
        if (selected.isValid()) {
            color = selected;
            updateColor();
        }
    });
    connect(removeColor, &QToolButton::clicked, &dialog, [&] {
        color = QColor();
        updateColor();
    });
    updateColor();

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
        apiClient.updateContext(context->id, title->text().trimmed(), icon, color);
    } else {
        apiClient.createContext(title->text().trimmed(), icon, color);
    }
}
