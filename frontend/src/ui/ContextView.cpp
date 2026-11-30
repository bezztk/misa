#include "ContextView.h"
#include "Theme.h"

#include "ContextMenuStyle.h"

#include "DialogUtils.h"
#include "PursuitUi.h"
#include "../api/ApiClient.h"

#include <QBuffer>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int LIST_WIDTH = 680;
constexpr int CARD_HEIGHT = 54;
constexpr int MENU_SIZE = 28;
constexpr int ICON_SIZE = 20;

class ContextCardTitle final : public QLabel {
public:
    ContextCardTitle(QString title, QWidget *parent) : QLabel(parent), title(std::move(title)) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto titleFont = font();
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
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

QString cardBackground(const QColor &color) {
    if (!color.isValid()) {
        return Theme::value("surfaceRaised");
    }
    const QColor tint = contextTint(color);
    return QString("rgba(%1, %2, %3, %4)")
        .arg(tint.red()).arg(tint.green()).arg(tint.blue()).arg(tint.alpha());
}

QLabel *addDetailLabel(QVBoxLayout &layout, const QString &text) {
    auto *label = new QLabel(text, layout.parentWidget());
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    layout.addWidget(label);
    return label;
}
}

ContextView::ContextView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), scroll(new QScrollArea(this)) {
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(Theme::metric("spaceLg"), Theme::metric("spaceLg"),
        Theme::metric("spaceLg"), Theme::metric("spaceSm"));

    scroll->setAccessibleName("Kontexte");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMaximumWidth(LIST_WIDTH);
    scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *cards = new QWidget;
    cardsLayout = new QVBoxLayout(cards);
    cardsLayout->setContentsMargins(0, 0, 0, 0);
    cardsLayout->setSpacing(Theme::metric("spaceXs"));
    cardsLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(cards);
    cards->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    layout->addStretch();
    layout->addWidget(scroll, 1);
    layout->addStretch();

    connect(&apiClient, &ApiClient::contextsReceived, this, &ContextView::renderContexts);
    connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &received) {
        tasks = received;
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
                if (field == DomainNodeField::Name) {
                    updateNode(id, [&value](DomainNode &node) { node.name = value.toString(); });
                }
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
}

void ContextView::openCreateDialog() {
    openContextDialog(std::nullopt);
}

void ContextView::renderContexts() {
    const int scrollPosition = scroll->verticalScrollBar()->value();
    while (QLayoutItem *item = cardsLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    for (const Context &context : apiClient.contexts()) {
        const QString countText = context.entityCount == 1
            ? "1 verknüpfter Eintrag"
            : QString("%1 verknüpfte Einträge").arg(context.entityCount);
        auto *card = new QFrame(cardsLayout->parentWidget());
        card->setObjectName("contextCard");
        card->setAccessibleName(context.title);
        card->setAccessibleDescription(countText);
        card->setAttribute(Qt::WA_StyledBackground);
        card->setStyleSheet(Theme::style(Theme::contextCard).arg(cardBackground(context.color)));

        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(0, 0, 0, 0);
        cardLayout->setSpacing(0);
        auto *header = new QWidget(card);
        header->setFixedHeight(CARD_HEIGHT);
        auto *headerLayout = new QHBoxLayout(header);
        const int inset = Theme::metric("spaceLg");
        headerLayout->setContentsMargins(Theme::metric("spaceSm"), 0, inset, 0);
        headerLayout->setSpacing(Theme::metric("spaceSm"));
        auto *toggle = new QToolButton(header);
        toggle->setCheckable(true);
        toggle->setFixedSize(MENU_SIZE, MENU_SIZE);
        toggle->setCursor(Qt::PointingHandCursor);
        headerLayout->addWidget(toggle);

        const QIcon icon = contextIcon(context.icon);
        if (!icon.isNull()) {
            auto *iconLabel = new QLabel(header);
            iconLabel->setPixmap(icon.pixmap(QSize(ICON_SIZE, ICON_SIZE), card->devicePixelRatioF()));
            headerLayout->addWidget(iconLabel);
        }
        headerLayout->addWidget(new ContextCardTitle(context.title, header), 1);
        auto *count = new QLabel(countText, header);
        count->setForegroundRole(QPalette::PlaceholderText);
        headerLayout->addWidget(count);

        auto *actions = new QToolButton(header);
        actions->setIcon(QIcon(":/assets/icons/actions/option.png"));
        actions->setIconSize(Theme::iconSize("iconAction"));
        actions->setAccessibleName("Aktionen für " + context.title);
        actions->setToolTip("Kontextaktionen");
        actions->setFixedSize(MENU_SIZE, MENU_SIZE);
        actions->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(actions);
        auto *edit = menu->addAction(QIcon(":/assets/icons/actions/edit.png"), "Bearbeiten");
        auto *remove = menu->addAction(contextMenuDeleteIcon(), "Löschen");
        actions->setMenu(menu);
        connect(edit, &QAction::triggered, this, [this, context] { openContextDialog(context); });
        connect(remove, &QAction::triggered, this,
                [this, id = context.id] { apiClient.deleteContext(id); });
        headerLayout->addWidget(actions);
        cardLayout->addWidget(header);

        auto *details = new QWidget(card);
        auto *detailsLayout = new QVBoxLayout(details);
        detailsLayout->setContentsMargins(inset, 0, inset, inset);
        detailsLayout->setSpacing(Theme::metric("spaceSm"));
        cardLayout->addWidget(details);

        const auto applyExpansion = [this, id = context.id, title = context.title, toggle, details,
                                     detailsLayout](const bool open) {
            toggle->setArrowType(open ? Qt::UpArrow : Qt::DownArrow);
            const QString action = open ? "Einklappen" : "Ausklappen";
            toggle->setToolTip(action);
            toggle->setAccessibleName(title + " " + action.toLower());
            if (open && detailsLayout->count() == 0) {
                populateDetails(*detailsLayout, id);
            }
            details->setVisible(open);
        };
        const bool expanded = expandedContexts.contains(context.id);
        toggle->setChecked(expanded);
        applyExpansion(expanded);
        connect(toggle, &QToolButton::toggled, card,
                [this, id = context.id, applyExpansion](const bool open) {
                    if (open) {
                        expandedContexts.insert(id);
                    } else {
                        expandedContexts.remove(id);
                    }
                    applyExpansion(open);
                });

        cardsLayout->addWidget(card);
    }
    cardsLayout->activate();
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void ContextView::populateDetails(QVBoxLayout &layout, const int contextId) {
    const auto addTask = [this](QVBoxLayout &section, const Task &task) {
        static const QIcon taskIcon(":/assets/icons/features/checklist.png");
        auto *button = new ContextEntryButton(taskIcon, task.name, section.parentWidget());
        button->setObjectName("contextTaskLink");
        section.addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, id = task.id] { emit openTaskRequested(id); });
    };

    for (const Task &task : tasks) {
        if (task.isOpen() && !task.domainNodeId && std::ranges::contains(task.contextIds, contextId)) {
            if (layout.count() == 0) {
                addDetailLabel(layout, "Aufgaben")->setObjectName("contextEntryHeading");
            }
            addTask(layout, task);
        }
    }

    auto *nodes = new QVBoxLayout;
    nodes->setContentsMargins(Theme::metric("spaceLg"), 0, 0, 0);
    nodes->setSpacing(Theme::metric("spaceSm"));
    for (const DomainNode &node : domainNodes) {
        if (node.contextId != contextId) {
            continue;
        }
        auto *card = new QFrame(layout.parentWidget());
        card->setObjectName("contextNodeCard");
        auto *cardLayout = new QVBoxLayout(card);
        const int inset = Theme::metric("spaceSm");
        cardLayout->setContentsMargins(inset, inset, inset, inset);
        cardLayout->setSpacing(inset);

        static const QIcon nodeIcon(":/assets/icons/features/node.png");
        auto *title = new ContextEntryButton(nodeIcon, node.name, card);
        title->setObjectName("contextNodeLink");
        cardLayout->addWidget(title);
        connect(title, &QPushButton::clicked, this, [this, id = node.id, name = node.name] {
            emit openDomainNodeRequested(id, name);
        });

        bool hasTasks = false;
        for (const Task &task : tasks) {
            if (task.isOpen() && task.domainNodeId == node.id) {
                if (!hasTasks) {
                    addDetailLabel(*cardLayout, "Aufgaben")->setObjectName("contextEntryHeading");
                    hasTasks = true;
                }
                addTask(*cardLayout, task);
            }
        }

        const auto goals = pursuitGoalValues(node.pursuit, apiClient.metadata());
        if (!goals.empty()) {
            auto *divider = new QFrame(card);
            divider->setObjectName("contextPursuitDivider");
            divider->setFixedHeight(Theme::metric("borderWidth"));
            cardLayout->addWidget(divider);

            auto *heading = new QHBoxLayout;
            heading->setSpacing(inset);
            auto *icon = new QLabel(card);
            static const QIcon pursuitIcon(":/assets/icons/features/arrows-up-pursuit.png");
            icon->setPixmap(pursuitIcon.pixmap(Theme::iconSize("iconStandard"), card->devicePixelRatioF()));
            heading->addWidget(icon);
            auto *label = new QLabel("Bestrebung", card);
            label->setObjectName("contextEntryHeading");
            heading->addWidget(label, 1);
            cardLayout->addLayout(heading);

            auto *form = new QFormLayout;
            form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
            form->setRowWrapPolicy(QFormLayout::WrapLongRows);
            form->setHorizontalSpacing(Theme::metric("spaceLg"));
            form->setVerticalSpacing(Theme::metric("spaceXs"));
            for (const auto &[goalLabel, goalValue] : goals) {
                auto *field = new QLabel(goalLabel, card);
                field->setObjectName("contextGoalLabel");
                auto *value = new QLabel(goalValue, card);
                value->setTextFormat(Qt::PlainText);
                value->setWordWrap(true);
                form->addRow(field, value);
            }
            cardLayout->addLayout(form);
        }
        nodes->addWidget(card);
    }

    if (nodes->count() > 0) {
        if (layout.count() > 0) {
            layout.addSpacing(Theme::metric("spaceXs"));
        }
        addDetailLabel(layout, "Aufschriebe")->setObjectName("contextEntryHeading");
        layout.addLayout(nodes);
    } else {
        delete nodes;
    }

    if (layout.count() == 0) {
        addDetailLabel(layout, "Keine aktiven Einträge.")->setForegroundRole(QPalette::PlaceholderText);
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
