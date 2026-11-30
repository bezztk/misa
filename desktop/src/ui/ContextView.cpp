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
#include <QFileDialog>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int CONTEXT_HEADER_HEIGHT = 108;
constexpr int GOAL_HEADER_HEIGHT = 48;
constexpr int MENU_SIZE = 28;
constexpr int CONTEXT_TOGGLE_SIZE = 40;
constexpr int CONTEXT_ARROW_SIZE = 24;
constexpr int CONTEXT_ICON_SIZE = 44;
constexpr int CONTEXT_TINT_FOCUS = CONTEXT_HEADER_HEIGHT * 3 / 5;

QImage contextTintImage(const QColor &tint) {
    QImage image(128, 128, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    const auto tintAt = [&tint](const qreal opacity) {
        QColor color = tint;
        color.setAlpha(qRound(tint.alpha() * opacity));
        return color;
    };
    QLinearGradient vertical(0, 0, 0, image.height());
    vertical.setStops({
        {0.0, tintAt(0.0)}, {0.2, tintAt(0.50)}, {0.5, tint}, {0.6, tintAt(0.80)},
        {0.72, tintAt(0.56)}, {0.9, tintAt(0.30)}, {0.97, tintAt(0.19)}, {1.0, tintAt(0.0)}
    });
    QLinearGradient horizontal(0, 0, image.width(), 0);
    horizontal.setStops({
        {0.0, Qt::transparent}, {0.08, QColor(0, 0, 0, 67)}, {0.24, QColor(0, 0, 0, 183)},
        {0.39, QColor(0, 0, 0, 239)}, {0.5, Qt::black}, {0.61, QColor(0, 0, 0, 239)},
        {0.76, QColor(0, 0, 0, 183)}, {0.92, QColor(0, 0, 0, 67)}, {1.0, Qt::transparent}
    });
    QPainter painter(&image);
    painter.fillRect(image.rect(), vertical);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    painter.fillRect(image.rect(), horizontal);
    painter.end();
    return image;
}

class FadingSurface final : public QFrame {
public:
    enum class Shape { Centered, HeaderOnly, WholeContext };

    FadingSurface(QColor tint, QWidget *parent, const Shape shape = Shape::Centered)
        : QFrame(parent), tint(std::move(tint)), shape(shape),
          wholeContextTint(shape == Shape::WholeContext ? contextTintImage(this->tint) : QImage()) {}

protected:
    void paintEvent(QPaintEvent *event) override {
        QFrame::paintEvent(event);
        QPainter painter(this);
        if (shape == Shape::WholeContext) {
            const int focusY = qMin(CONTEXT_TINT_FOCUS, height());
            const int tintMiddle = wholeContextTint.height() / 2;
            const int tintWidth = wholeContextTint.width();
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(QRect(0, 0, width(), focusY), wholeContextTint,
                QRect(0, 0, tintWidth, tintMiddle));
            painter.drawImage(QRect(0, focusY, width(), height() - focusY), wholeContextTint,
                QRect(0, tintMiddle, tintWidth, tintMiddle));
            return;
        }

        const int depth = shape == Shape::HeaderOnly ? qMin(height(), CONTEXT_HEADER_HEIGHT) : height();
        if (depth == 0) {
            return;
        }
        const qreal focus = shape == Shape::HeaderOnly ? qreal(CONTEXT_TINT_FOCUS) / depth : 0.5;
        QRadialGradient gradient(0.5, 0.5, 0.5, 0.5, focus);
        gradient.setCoordinateMode(QGradient::ObjectMode);
        auto stop = tint;
        gradient.setColorAt(0.0, stop);
        stop.setAlpha(qRound(tint.alpha() * 0.48));
        gradient.setColorAt(0.22, stop);
        stop.setAlpha(qRound(tint.alpha() * 0.17));
        gradient.setColorAt(0.55, stop);
        stop.setAlpha(0);
        gradient.setColorAt(1.0, stop);

        painter.fillRect(QRect(0, 0, width(), depth), gradient);
    }

private:
    QColor tint;
    Shape shape;
    QImage wholeContextTint;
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

class PursuitValueLabel final : public QLabel {
public:
    PursuitValueLabel(const QString &value, const char *role, QWidget *parent)
        : QLabel(parent) {
        setObjectName(role);
        setTextFormat(Qt::PlainText);
        setText(value);
        setWordWrap(true);
    }

    QSize sizeHint() const override {
        ensurePolished();
        return {fontMetrics().horizontalAdvance(text()) + 1, fontMetrics().height()};
    }
};

QWidget *createPursuitColumn(const std::vector<PursuitGoalDisplay> &pursuits, QWidget *parent) {
    auto *column = new QWidget(parent);
    column->setObjectName("contextPursuits");
    auto *grid = new QGridLayout(column);
    const int inset = Theme::metric("spaceXs");
    grid->setContentsMargins(0, Theme::metric("spaceSm"), inset, 0);
    grid->setHorizontalSpacing(inset);
    grid->setVerticalSpacing(Theme::metric("spaceTight"));

    static const QIcon checkIcon = Icons::get(Icons::Check, Theme::color("statusCompleted"));
    static const QIcon arrowIcon = Icons::get(Icons::ArrowRight, Theme::color("textDisabled"));
    const QSize iconSize = Theme::iconSize("iconSmall");
    int row = 0;
    for (const auto &pursuit : pursuits) {
        auto *label = new QLabel(pursuit.label, column);
        grid->addWidget(label, row, 1, Qt::AlignTop);
        auto *marker = new QLabel(column);
        const QIcon &icon = pursuit.reached ? checkIcon : arrowIcon;
        marker->setPixmap(icon.pixmap(iconSize, column->devicePixelRatioF()));

        if (pursuit.reached) {
            grid->addWidget(marker, row, 0, Qt::AlignTop);
            auto *target = new PursuitValueLabel(pursuit.target, "contextPursuitReached", column);
            target->setAccessibleName(QStringLiteral("%1: %2 (erreicht)").arg(pursuit.label, pursuit.target));
            grid->addWidget(target, row, 2, 1, 3, Qt::AlignTop);
        } else {
            auto *current = new PursuitValueLabel(pursuit.current, "contextPursuitCurrent", column);
            grid->addWidget(current, row, 2, Qt::AlignTop);
            grid->addWidget(marker, row, 3, Qt::AlignTop);
            auto *target = new PursuitValueLabel(pursuit.target, "contextPursuitTarget", column);
            target->setAccessibleName(
                QStringLiteral("%1: %2 → %3").arg(pursuit.label, pursuit.current, pursuit.target));
            grid->addWidget(target, row, 4, Qt::AlignTop);
        }
        ++row;
    }

    return column;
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
    : QWidget(parent), apiClient(apiClient), scroll(new QScrollArea(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    scroll->setAccessibleName("Kontexte");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget;
    content->setStyleSheet(Theme::style(Theme::contextSections));
    contextsLayout = new QVBoxLayout(content);
    contextsLayout->setContentsMargins(0, 0, 0, 0);
    contextsLayout->setSpacing(0);
    contextsLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll);

    connect(&apiClient, &ApiClient::contextsReceived, this, &ContextView::renderContexts);
    connect(&apiClient, &ApiClient::contextsChanged, this, [this] { this->apiClient.getDomainTree(); });
    connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &received) {
        tasks = received;
        renderContexts();
    });
    connect(&apiClient, &ApiClient::ideasReceived, this, [this](const std::vector<Idea> &received) {
        ideas = received;
        renderContexts();
    });
    connect(&apiClient, &ApiClient::domainTreeReceived, this,
            [this](const std::vector<MetadataItem> &, const std::vector<DomainNode> &received) {
                domainNodes = received;
                renderContexts();
            });
    connect(&apiClient, &ApiClient::metadataReceived, this, &ContextView::renderContexts);
    connect(&apiClient, &ApiClient::domainNodeCreated, this, [this](const DomainNode &node) {
        domainNodes.push_back(node);
        renderContexts();
    });

    const auto updateNode = [this](const int id, const auto &change) {
        const auto node = std::ranges::find(domainNodes, id, &DomainNode::id);
        if (node != domainNodes.end()) {
            change(*node);
            renderContexts();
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
        renderContexts();
    });
    const auto refreshCounts = [this] { this->apiClient.getContexts(); };
    connect(&apiClient, &ApiClient::taskCreated, this, refreshCounts);
    connect(&apiClient, &ApiClient::taskUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::taskDeleted, this, refreshCounts);
    connect(&apiClient, &ApiClient::ideaUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::ideaDeleted, this, refreshCounts);
    connect(&apiClient, &ApiClient::domainNodeContextUpdated, this, refreshCounts);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, refreshCounts);
    renderContexts();
    apiClient.getContexts();
    apiClient.getTasks();
    apiClient.getDomainTree();
    apiClient.getIdeas();
}

void ContextView::openCreateDialog() {
    openContextDialog(std::nullopt);
}

void ContextView::renderContexts() {
    const int scrollPosition = scroll->verticalScrollBar()->value();
    while (QLayoutItem *item = contextsLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    addContextSection(nullptr);
    for (const Context &context : apiClient.contexts()) {
        addContextSection(&context);
    }
    contextsLayout->activate();
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void ContextView::addContextSection(const Context *context) {
    const QString title = context ? context->title : QStringLiteral("Ohne Kontext");
    const int id = context ? context->id : 0;
    const QColor color = context ? context->color : QColor();
    QColor tint = color.isValid() ? color : Theme::color("textSecondary");
    tint.setAlpha(color.isValid() ? 60 : 20);
    const auto shape = color.isValid() ? FadingSurface::Shape::WholeContext : FadingSurface::Shape::HeaderOnly;
    auto *section = new FadingSurface(tint, contextsLayout->parentWidget(), shape);
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(0);

    auto *header = new QFrame(section);
    header->setObjectName("contextHeader");
    header->setAccessibleName(title);
    header->setFixedHeight(CONTEXT_HEADER_HEIGHT);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(Theme::metric("spaceSm"), 0, Theme::metric("spaceLg"), 0);
    headerLayout->setSpacing(Theme::metric("spaceSm"));
    auto *toggle = new QToolButton(header);
    toggle->setCheckable(true);
    toggle->setFixedSize(CONTEXT_TOGGLE_SIZE, CONTEXT_TOGGLE_SIZE);
    toggle->setIconSize(QSize(CONTEXT_ARROW_SIZE, CONTEXT_ARROW_SIZE));
    toggle->setCursor(Qt::PointingHandCursor);
    headerLayout->addWidget(toggle);

    const QIcon icon = context ? contextIcon(context->icon) : QIcon();
    if (!icon.isNull()) {
        auto *iconLabel = new QLabel(header);
        const QSize iconSize(CONTEXT_ICON_SIZE, CONTEXT_ICON_SIZE);
        const qreal pixelRatio = header->devicePixelRatioF();
        QPixmap pixmap = icon.pixmap(iconSize, pixelRatio)
            .scaled(iconSize * pixelRatio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        pixmap.setDevicePixelRatio(pixelRatio);
        iconLabel->setPixmap(pixmap);
        iconLabel->setAlignment(Qt::AlignCenter);
        iconLabel->setFixedSize(iconSize);
        headerLayout->addWidget(iconLabel);
    }
    headerLayout->addWidget(new ContextSectionTitle(title, 28, QFont::Bold, header), 1);

    if (context) {
        const QString countText = context->entityCount == 1
            ? "1 verknüpfter Eintrag"
            : QString("%1 verknüpfte Einträge").arg(context->entityCount);
        auto *count = new QLabel(countText, header);
        count->setObjectName("contextHeaderDetail");
        headerLayout->addWidget(count);

        auto *menu = addActionsMenu(*headerLayout, "Kontextaktionen", "Aktionen für " + title);
        auto *createGoal = menu->addAction(Icons::get(Icons::Add), "Ziel erstellen");
        connect(createGoal, &QAction::triggered, this, [this, id] { openGoalDialog(id, std::nullopt); });
        auto *showCompleted = menu->addAction("Abgeschlossene Ziele anzeigen");
        showCompleted->setCheckable(true);
        showCompleted->setChecked(showCompletedGoals.contains(id));
        connect(showCompleted, &QAction::toggled, this, [this, id](const bool checked) {
            if (checked) {
                showCompletedGoals.insert(id);
                expandedContexts.insert(id);
            } else {
                showCompletedGoals.remove(id);
            }
            QMetaObject::invokeMethod(this, &ContextView::renderContexts, Qt::QueuedConnection);
        });
        menu->addSeparator();
        auto *edit = menu->addAction(Icons::get(Icons::Edit), "Bearbeiten");
        auto *remove = menu->addAction(Icons::get(Icons::Delete), "Löschen");
        connect(edit, &QAction::triggered, this, [this, context] { openContextDialog(*context); });
        connect(remove, &QAction::triggered, this, [this, id] { apiClient.deleteContext(id); });
    }
    sectionLayout->addWidget(header);

    auto *details = new QWidget(section);
    auto *detailsLayout = new QVBoxLayout(details);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    detailsLayout->setSpacing(0);
    sectionLayout->addWidget(details);

    const auto applyExpansion = [this, context, title, toggle, details, detailsLayout](const bool open) {
        updateExpansionButton(*toggle, title, open);
        if (open && detailsLayout->count() == 0) {
            populateDetails(*detailsLayout, context);
        }
        details->setVisible(open);
    };
    const bool expanded = expandedContexts.contains(id);
    toggle->setChecked(expanded);
    applyExpansion(expanded);
    connect(toggle, &QToolButton::toggled, section, [this, id, applyExpansion](const bool open) {
        if (open) {
            expandedContexts.insert(id);
        } else {
            expandedContexts.remove(id);
        }
        applyExpansion(open);
    });

    contextsLayout->addWidget(section);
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
        auto *nodeWidget = new FadingSurface(QColor(255, 255, 255, 15), layout.parentWidget());
        nodeWidget->setObjectName("contextNode");
        auto *nodeLayout = new QVBoxLayout(nodeWidget);
        const int inset = Theme::metric("spaceXs");
        nodeLayout->setContentsMargins(inset, inset, inset, inset);
        nodeLayout->setSpacing(inset);

        auto *header = new QHBoxLayout;
        header->setSpacing(Theme::metric("spaceSm"));
        nodeLayout->addLayout(header);
        auto *titleRow = new QWidget(nodeWidget);
        auto &row = *new QHBoxLayout(titleRow);
        row.setContentsMargins(0, 0, 0, 0);
        row.setSpacing(inset);
        header->addWidget(titleRow, 1, Qt::AlignTop);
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
        const int toggleSize = Theme::metric("spaceXl");
        if (visibleTasks.empty() && pursuits.empty()) {
            row.insertSpacing(0, toggleSize + row.spacing());
            continue;
        }

        auto *toggle = new QToolButton(row.parentWidget());
        toggle->setCheckable(true);
        toggle->setFixedSize(toggleSize, toggleSize);
        toggle->setIconSize(Theme::iconSize("iconSmall"));
        toggle->setCursor(Qt::PointingHandCursor);
        row.insertWidget(0, toggle);

        QWidget *pursuitColumn = nullptr;
        if (!pursuits.empty()) {
            title->setMinimumWidth(3 * toggleSize);
            pursuitColumn = createPursuitColumn(pursuits, nodeWidget);
            header->addWidget(pursuitColumn, 0, Qt::AlignTop);
        }

        QWidget *taskSection = nullptr;
        if (!visibleTasks.empty()) {
            taskSection = new QWidget(nodeWidget);
            nodeLayout->addWidget(taskSection);
            auto *taskList = new QVBoxLayout(taskSection);
            taskList->setContentsMargins(toggleSize + row.spacing() + Theme::metric("spaceMd"), 0, 0, 0);
            taskList->setSpacing(Theme::metric("spaceTight"));
            for (const Task *task : visibleTasks) {
                addTask(*taskList, *task, inContext);
            }
        }

        const std::pair placement{goal ? goal->entityId : 0, node.id};
        const auto applyExpansion = [toggle, pursuitColumn, taskSection, title = node.name](const bool open) {
            updateExpansionButton(*toggle, title, open);
            if (pursuitColumn) {
                pursuitColumn->setVisible(open);
            }
            if (taskSection) {
                taskSection->setVisible(open);
            }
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
        expandedContexts.insert(contextId);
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
        const QString file = QFileDialog::getOpenFileName(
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
