#include "LanguageView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int NewMeaning = -1;
constexpr int AnyLanguage = -1;
constexpr int UseMoreOften = 2;
constexpr int UseLessOften = 3;
constexpr int AvoidUsage = 4;
constexpr int IndicatorSize = 14;

enum ExpressionItemRole {
    HasExplanationRole = Qt::UserRole + 1,
    HasExampleRole,
    FavoriteRole,
    IdRole,
    MeaningIdRole,
    ContextIdRole
};

enum NavigationItemType {
    AllExpressionsItem = QTreeWidgetItem::UserType,
    UnassignedItem,
    ContextItem,
    MeaningItem
};

QColor usageColor(const int id) {
    switch (id) {
        case UseMoreOften: return Theme::color("accent");
        case UseLessOften:
        case AvoidUsage: return Theme::color("mediaCancelled");
        default: return Theme::color("textPrimary");
    }
}

class ExpressionRowDelegate final : public QStyledItemDelegate {
public:
    explicit ExpressionRowDelegate(QObject *parent)
        : QStyledItemDelegate(parent),
          quote(Icons::get(Icons::Quotes, Theme::color("textSecondary"))),
          favorite(Icons::get(Icons::Star, Theme::color("textSecondary"))) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        auto size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(option.fontMetrics.height() + 2 * Theme::metric("spaceXs"));
        return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        painter->save();
        painter->setClipRect(item.rect);
        const auto background = item.features.testFlag(QStyleOptionViewItem::Alternate)
            ? Theme::color("surfaceRaised") : Theme::color("surfaceBase");
        painter->fillRect(item.rect, background);
        paintListItemState(*painter, item.rect, item, false);

        const int padding = Theme::metric("spaceSm");
        const int gap = Theme::metric("spaceXs");
        auto textRect = item.rect.adjusted(padding, 0, -padding, 0);
        const auto paintIndicator = [&](const QIcon &icon) {
            icon.paint(painter, QRect(textRect.right() - IndicatorSize + 1,
                                     item.rect.center().y() - IndicatorSize / 2,
                                     IndicatorSize, IndicatorSize));
            textRect.adjust(0, 0, -IndicatorSize - gap, 0);
        };
        if (index.data(HasExplanationRole).toBool() || index.data(HasExampleRole).toBool()) {
            paintIndicator(quote);
        }
        if (index.data(FavoriteRole).toBool()) {
            paintIndicator(favorite);
        }

        painter->setFont(item.font);
        painter->setPen(item.palette.color(QPalette::Text));
        const auto content = item.fontMetrics.elidedText(item.text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, content);

        painter->restore();
    }

private:
    QIcon quote;
    QIcon favorite;
};

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    label->setSizePolicy(policy);
    return label;
}

QString optionName(const std::vector<LanguageOption> &options, const int id) {
    const auto option = std::ranges::find(options, id, &LanguageOption::id);
    return option == options.end() ? QString{} : option->name;
}

void addOptions(QComboBox &combo, const std::vector<LanguageOption> &options) {
    for (const auto &option : options) {
        combo.addItem(option.name, option.id);
    }
}

void addContexts(QComboBox &combo, const LanguageData &data) {
    for (const auto &context : data.contexts) {
        combo.addItem(context.name, context.id);
    }
}

void addMeanings(QComboBox &combo, const LanguageData &data) {
    for (const auto &context : data.contexts) {
        for (const auto &meaning : data.meanings) {
            if (meaning.contextId == context.id) {
                combo.addItem(QString("%1 / %2").arg(context.name, meaning.title), meaning.id);
            }
        }
    }
}

void updateFilter(QComboBox &combo, const QString &all, const std::vector<LanguageOption> &options) {
    const QSignalBlocker block(&combo);
    const int selected = combo.currentData().toInt();
    combo.clear();
    combo.addItem(all, 0);
    addOptions(combo, options);
    combo.setCurrentIndex(std::max(0, combo.findData(selected)));
}

QLabel *detailLabel(const QString &text, QWidget *parent, const char *size = "fontBody",
                    const char *color = "textPrimary") {
    auto *label = plainLabel(text, parent);
    auto font = label->font();
    font.setPixelSize(Theme::metric(size));
    label->setFont(font);
    label->setStyleSheet(QString("color: %1;").arg(Theme::value(color)));
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setContextMenuPolicy(Qt::NoContextMenu);
    return label;
}

void addDivider(QVBoxLayout &layout, QWidget *parent) {
    auto *divider = new QFrame(parent);
    divider->setFixedHeight(Theme::metric("borderWidth"));
    divider->setStyleSheet(Theme::style("background: ${textCollectionDivider};"));
    layout.addWidget(divider);
}

void setNavigationCount(QTreeWidgetItem &item, const qsizetype count) {
    auto font = item.treeWidget()->font();
    font.setPixelSize(Theme::metric("fontCaption"));
    item.setFont(1, font);
    item.setForeground(1, Theme::color("textSecondary"));
    item.setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item.setText(1, QString::number(count));
}
}

LanguageView::LanguageView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    const int inset = Theme::metric("spaceMd");
    auto *viewLayout = new QVBoxLayout(this);
    viewLayout->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    viewLayout->addWidget(splitter);

    auto *sidebar = new QWidget(splitter);
    sidebar->setMinimumWidth(140);
    splitter->addWidget(sidebar);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, inset, 0, 0);
    sidebarLayout->setSpacing(Theme::metric("spaceXs"));
    auto navigationFont = font();
    navigationFont.setPixelSize(Theme::metric("fontBody") + 1);
    const auto createNavigation = [this, sidebar, navigationFont](const QString &name) {
        auto *tree = new QTreeWidget(sidebar);
        tree->setAccessibleName(name);
        tree->setColumnCount(2);
        tree->setHeaderHidden(true);
        tree->header()->setStretchLastSection(false);
        tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        tree->setFont(navigationFont);
        tree->setFrameShape(QFrame::NoFrame);
        tree->setUniformRowHeights(true);
        tree->setSelectionBehavior(QAbstractItemView::SelectRows);
        tree->setSelectionMode(QAbstractItemView::SingleSelection);
        tree->setMouseTracking(true);
        tree->setStyleSheet(Theme::style(R"(
            QTreeWidget { background: ${surfaceBase}; }
            QTreeWidget::item { padding: ${spaceTight}px ${spaceSm}px; }
            QTreeWidget::item:hover { background: ${stateHover}; }
            QTreeWidget::item:selected { background: ${stateSelected}; color: ${textPrimary}; }
        )"));
        tree->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tree, &QTreeWidget::customContextMenuRequested, this, [this, tree](const QPoint &position) {
            showNavigationMenu(*tree, position);
        });
        return tree;
    };

    quickNavigation = createNavigation("Ausdrucksgruppen");
    quickNavigation->setRootIsDecorated(false);
    quickNavigation->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    quickNavigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *all = new QTreeWidgetItem(quickNavigation, {"Alle Ausdrücke"}, AllExpressionsItem);
    auto *unassigned = new QTreeWidgetItem(quickNavigation, {"Nicht zugeordnet"}, UnassignedItem);
    setNavigationCount(*all, 0);
    setNavigationCount(*unassigned, 0);
    quickNavigation->setCurrentItem(all);
    quickNavigation->setFixedHeight(quickNavigation->sizeHintForRow(0) + quickNavigation->sizeHintForRow(1));
    sidebarLayout->addWidget(quickNavigation);

    auto *contextHeader = new QHBoxLayout;
    contextHeader->setContentsMargins(inset, Theme::metric("spaceXs"), inset, 0);
    auto *contextTitle = detailLabel("KONTEXTE", sidebar, "fontCaption", "textSecondary");
    contextTitle->setTextInteractionFlags(Qt::NoTextInteraction);
    contextHeader->addWidget(contextTitle, 1);
    auto *addContext = new QToolButton(sidebar);
    addContext->setAutoRaise(true);
    addContext->setIcon(Icons::get(Icons::Add));
    addContext->setToolTip("Kontext erstellen");
    addContext->setAccessibleName("Kontext erstellen");
    connect(addContext, &QToolButton::clicked, this, &LanguageView::createContext);
    contextHeader->addWidget(addContext);
    sidebarLayout->addLayout(contextHeader);

    contextTree = createNavigation("Kontexte und Bedeutungen");
    contextTree->setIndentation(inset);
    contextTree->setExpandsOnDoubleClick(false);
    sidebarLayout->addWidget(contextTree, 1);

    auto *middle = new QWidget(splitter);
    splitter->addWidget(middle);
    auto *layout = new QVBoxLayout(middle);
    layout->setContentsMargins(0, inset, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    listTitle = detailLabel(all->text(0), middle, "fontSection");
    auto titleFont = listTitle->font();
    titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    listTitle->setFont(titleFont);
    listTitle->setContentsMargins(inset, 0, inset, 0);
    layout->addWidget(listTitle);

    auto *toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(inset, 0, inset, 0);
    search = addSearchField(*toolbar, "In Deutsch, Englisch und Türkisch suchen");
    search->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    layout->addLayout(toolbar);

    auto *filterScroll = new QScrollArea(middle);
    filterScroll->setWidgetResizable(true);
    filterScroll->setFrameShape(QFrame::NoFrame);
    filterScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    filterScroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    filterScroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    const int filterHeight = Theme::metric("formFieldHeight");
    filterScroll->setFixedHeight(filterHeight);
    auto *scrollBar = filterScroll->horizontalScrollBar();
    connect(scrollBar, &QScrollBar::rangeChanged, filterScroll,
            [filterScroll, scrollBar, filterHeight](const int min, const int max) {
        filterScroll->setFixedHeight(filterHeight + (min < max ? scrollBar->sizeHint().height() : 0));
    });

    auto *filterContent = new QWidget;
    auto *filters = new QHBoxLayout(filterContent);
    filters->setContentsMargins(inset, 0, inset, 0);
    filters->setSpacing(Theme::metric("spaceXs"));
    typeFilter = addFilterComboBox(*filters, "Ausdruckstyp");
    partOfSpeechFilter = addFilterComboBox(*filters, "Wortart");
    languageFilter = addFilterComboBox(*filters, "Sprache");
    usageGoalFilter = addFilterComboBox(*filters, "Sprachgebrauchsziel");
    favoriteFilter = addFilterComboBox(*filters, "Favoriten");
    updateFilter(*typeFilter, "Alle Typen", {});
    updateFilter(*partOfSpeechFilter, "Alle Wortarten", {});
    updateFilter(*usageGoalFilter, "Alle Gebrauchsziele", {});
    languageFilter->addItem("Alle Sprachen", AnyLanguage);
    QStringList headers{"Typ / Wortart"};
    for (std::size_t index = 0; index < std::size(expressionLanguages); ++index) {
        const auto name = QString::fromUtf8(expressionLanguages[index].name);
        languageFilter->addItem(name, static_cast<int>(index));
        headers.append(name);
    }
    favoriteFilter->addItem("Alle Einträge", false);
    favoriteFilter->addItem("Nur Favoriten", true);
    for (auto *filter : {typeFilter, partOfSpeechFilter, languageFilter, usageGoalFilter, favoriteFilter}) {
        connect(filter, &QComboBox::currentIndexChanged, this, [this] { applyFilters(); });
    }
    filters->addStretch();
    filterScroll->setWidget(filterContent);
    layout->addWidget(filterScroll);

    listMessage = detailLabel("Ausdrücke werden geladen …", middle, "fontCaption", "textSecondary");
    listMessage->setContentsMargins(inset, 0, inset, 0);
    layout->addWidget(listMessage);

    table = new QTreeWidget(middle);
    table->setHeaderLabels(headers);
    table->setAccessibleName("Ausdrücke");
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setFrameShape(QFrame::NoFrame);
    table->setWordWrap(false);
    table->setRootIsDecorated(false);
    table->setItemsExpandable(false);
    table->setUniformRowHeights(true);
    table->setMouseTracking(true);
    table->setItemDelegate(new ExpressionRowDelegate(table));
    auto tableFont = table->font();
    tableFont.setPixelSize(Theme::metric("fontBody") + 1);
    table->setFont(tableFont);
    table->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    table->header()->setSectionsMovable(false);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(QHeaderView::Stretch);
    table->header()->setSectionResizeMode(0, QHeaderView::Fixed);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QTreeWidget::customContextMenuRequested, this, &LanguageView::showTableMenu);
    layout->addWidget(table, 1);

    details = new QScrollArea(splitter);
    details->setMinimumWidth(245);
    details->setAccessibleName("Ausdrucksdetails");
    details->setWidgetResizable(true);
    details->setFrameShape(QFrame::NoFrame);
    details->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    details->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    splitter->addWidget(details);
    splitter->setSizes({240, 680, 330});
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    details->hide();

    connect(search, &QLineEdit::textChanged, this, [this] { applyFilters(); });
    const auto connectNavigation = [this](QTreeWidget *active, QTreeWidget *other) {
        connect(active, &QTreeWidget::currentItemChanged, this, [this, other](const QTreeWidgetItem *current) {
            if (current) {
                const QSignalBlocker block(other);
                other->clearSelection();
                other->setCurrentItem(nullptr);
                applyFilters();
            }
        });
    };
    connectNavigation(quickNavigation, contextTree);
    connectNavigation(contextTree, quickNavigation);
    connect(contextTree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *context) {
        const auto *selected = contextTree->currentItem();
        if (selected && selected->parent() == context) {
            contextTree->setCurrentItem(context);
        }
    });
    connect(table, &QTreeWidget::itemSelectionChanged, this, [this] { loadSelection(); });
    connect(table, &QTreeWidget::itemDoubleClicked, this, [this] { loadSelection(false, true); });
    connect(&apiClient, &ApiClient::expressionsChanged, this, &LanguageView::refresh);
    refresh();
}

void LanguageView::createExpression() {
    if (loaded) {
        editExpression({});
        return;
    }
    createAfterLoad = true;
    if (!loading) {
        refresh();
    }
}

void LanguageView::createContext() {
    editContext(0, {});
}

void LanguageView::refresh() {
    loading = true;
    if (!loaded) {
        listMessage->setText("Ausdrücke werden geladen …");
    }
    apiClient.getLanguageData(*this, [this, request = ++requestId](std::optional<LanguageData> result) {
        if (request != requestId) {
            return;
        }
        loading = false;
        const bool openEditor = std::exchange(createAfterLoad, false);
        if (!result) {
            listMessage->setText("Ausdrücke konnten nicht geladen werden.");
            listMessage->show();
            return;
        }
        loaded = true;
        data = std::move(*result);
        updateFilter(*typeFilter, "Alle Typen", data.expressionTypes);
        updateFilter(*partOfSpeechFilter, "Alle Wortarten", data.partsOfSpeech);
        updateFilter(*usageGoalFilter, "Alle Gebrauchsziele", data.usageGoals);
        renderNavigation();
        renderTable();
        if (openEditor) {
            createExpression();
        }
    });
}

void LanguageView::renderNavigation() {
    const QSignalBlocker blockTree(contextTree);
    const QSignalBlocker blockQuick(quickNavigation);
    const auto *selected = contextTree->currentItem();
    const int selectedType = selected ? selected->type() : 0;
    const int selectedGroupId = selected ? selected->data(0, IdRole).toInt() : 0;
    QSet<int> collapsed;
    for (int index = 0; index < contextTree->topLevelItemCount(); ++index) {
        const auto *context = contextTree->topLevelItem(index);
        if (!context->isExpanded() && context->childCount() > 0) {
            collapsed.insert(context->data(0, IdRole).toInt());
        }
    }
    contextTree->clear();

    QHash<int, qsizetype> meaningCounts;
    for (const auto &expression : data.expressions) {
        ++meaningCounts[expression.meaningId];
    }
    setNavigationCount(*quickNavigation->topLevelItem(0), static_cast<qsizetype>(data.expressions.size()));
    setNavigationCount(*quickNavigation->topLevelItem(1), meaningCounts.value(0));

    QHash<int, QTreeWidgetItem *> contexts;
    QTreeWidgetItem *restore = nullptr;
    for (const auto &context : data.contexts) {
        auto *item = new QTreeWidgetItem(contextTree, {context.name}, ContextItem);
        item->setData(0, IdRole, context.id);
        item->setToolTip(0, QString("<qt>%1</qt>").arg(context.name.toHtmlEscaped()));
        contexts.insert(context.id, item);
        if (selectedType == ContextItem && selectedGroupId == context.id) {
            restore = item;
        }
    }

    QHash<int, qsizetype> contextCounts;
    for (const auto &meaning : data.meanings) {
        auto *parent = contexts.value(meaning.contextId);
        auto *item = new QTreeWidgetItem(parent, {meaning.title}, MeaningItem);
        item->setData(0, IdRole, meaning.id);
        item->setToolTip(0, QString("<qt>%1</qt>").arg(meaning.title.toHtmlEscaped()));
        const auto count = meaningCounts.value(meaning.id);
        setNavigationCount(*item, count);
        contextCounts[meaning.contextId] += count;
        if (selectedType == MeaningItem && selectedGroupId == meaning.id) {
            restore = item;
        }
    }

    for (auto it = contexts.cbegin(); it != contexts.cend(); ++it) {
        setNavigationCount(*it.value(), contextCounts.value(it.key()));
        it.value()->setExpanded(it.value()->childCount() > 0 && !collapsed.contains(it.key()));
    }
    if (restore) {
        if (auto *parent = restore->parent()) {
            parent->setExpanded(true);
        }
        contextTree->setCurrentItem(restore);
    } else if (!quickNavigation->currentItem()) {
        quickNavigation->setCurrentItem(quickNavigation->topLevelItem(0));
    }
}

void LanguageView::renderTable() {
    const int padding = Theme::metric("spaceSm");
    const int gap = Theme::metric("spaceXs");
    const int iconSpace = IndicatorSize + gap;
    auto typeFont = table->font();
    typeFont.setPixelSize(Theme::metric("fontCaption"));
    const QFontMetrics typeMetrics(typeFont);
    int typeWidth = table->header()->fontMetrics().horizontalAdvance("Typ / Wortart") + padding * 2;
    QHash<int, int> meaningContexts;
    for (const auto &meaning : data.meanings) {
        meaningContexts.insert(meaning.id, meaning.contextId);
    }
    {
        const QSignalBlocker block(table);
        table->clear();
        for (const auto &expression : data.expressions) {
            auto *item = new QTreeWidgetItem(table);
            item->setData(0, IdRole, expression.id);
            item->setData(0, MeaningIdRole, expression.meaningId);
            item->setData(0, ContextIdRole, meaningContexts.value(expression.meaningId));
            const auto type = optionName(data.expressionTypes, expression.expressionTypeId);
            const auto part = optionName(data.partsOfSpeech, expression.partOfSpeechId);
            const auto metadata = part.isEmpty() ? type : QString("%1 · %2").arg(type, part);
            item->setText(0, metadata);
            item->setFont(0, typeFont);
            item->setForeground(0, Theme::color("textSecondary"));
            item->setData(0, HasExplanationRole, expression.hasExplanation);
            QStringList description{type};
            if (!part.isEmpty()) {
                description.append(part);
            }
            if (expression.hasExplanation) {
                description.append("Erklärung vorhanden");
            }
            item->setToolTip(0, description.join('\n'));
            item->setData(0, Qt::AccessibleTextRole, description.join(", "));
            const int width = typeMetrics.horizontalAdvance(metadata) + padding * 2
                + (expression.hasExplanation ? iconSpace : 0);
            typeWidth = std::max(typeWidth, width);

            for (std::size_t column = 0; column < expression.translations.size(); ++column) {
                const auto &translation = expression.translations[column];
                const bool missing = translation.content.isEmpty();
                const int cell = static_cast<int>(column) + 1;
                item->setText(cell, missing ? QString("—") : translation.content);
                item->setData(cell, FavoriteRole, translation.isFavorite);
                item->setData(cell, HasExampleRole, translation.hasExampleSentence);
                item->setForeground(cell, missing ? Theme::color("textSecondary") : usageColor(translation.usageGoalId));
                auto font = table->font();
                font.setStrikeOut(!missing && translation.usageGoalId == AvoidUsage);
                item->setFont(cell, font);

                const QString description = translation.noDirectTranslation ? "Keine direkte Übersetzung" : "Noch nicht erfasst";
                QStringList tooltip{missing ? description : translation.content};
                if (translation.usageGoalId != NeutralUsageGoalId) {
                    tooltip.append(optionName(data.usageGoals, translation.usageGoalId));
                }
                if (translation.isFavorite) {
                    tooltip.append("Favorit");
                }
                if (translation.hasExampleSentence) {
                    tooltip.append("Beispielsatz vorhanden");
                }
                item->setToolTip(cell, QString("<qt>%1</qt>").arg(tooltip.join('\n').toHtmlEscaped().replace('\n', "<br>")));
                item->setData(cell, Qt::AccessibleTextRole, tooltip.join(", "));
            }
            if (expression.id == selectedId) {
                table->setCurrentItem(item);
            }
        }
        table->setColumnWidth(0, typeWidth);
    }
    applyFilters(true);
}

void LanguageView::applyFilters(const bool refreshDetails) {
    if (!loaded) {
        return;
    }
    const auto *group = contextTree->currentItem() ? contextTree->currentItem() : quickNavigation->currentItem();
    const int groupId = group->data(0, IdRole).toInt();
    listTitle->setText(group->parent()
        ? QString("%1 / %2").arg(group->parent()->text(0), group->text(0)) : group->text(0));

    const auto query = search->text().trimmed();
    const int type = typeFilter->currentData().toInt();
    const int partOfSpeech = partOfSpeechFilter->currentData().toInt();
    const int language = languageFilter->currentData().toInt();
    const int goal = usageGoalFilter->currentData().toInt();
    const bool favorites = favoriteFilter->currentData().toBool();

    bool hasExpressions = false;
    bool hasMatches = false;
    {
        const QSignalBlocker block(table);
        const auto *selected = table->selectedItems().value(0);
        for (std::size_t row = 0; row < data.expressions.size(); ++row) {
            const auto &expression = data.expressions[row];
            auto *item = table->topLevelItem(static_cast<int>(row));
            bool inGroup = true;
            switch (group->type()) {
                case UnassignedItem: inGroup = expression.meaningId == 0; break;
                case ContextItem: inGroup = item->data(0, ContextIdRole).toInt() == groupId; break;
                case MeaningItem: inGroup = expression.meaningId == groupId; break;
            }
            if (!inGroup) {
                item->setHidden(true);
                continue;
            }
            hasExpressions = true;
            const bool matchesSearch = query.isEmpty() || std::ranges::any_of(expression.translations,
                [&query](const auto &translation) { return translation.content.contains(query, Qt::CaseInsensitive); });
            const auto matchesPreferences = [goal, favorites](const ExpressionTranslationRow &translation) {
                return (goal == 0 || translation.usageGoalId == goal) && (!favorites || translation.isFavorite);
            };
            const bool matchesLanguage = language == AnyLanguage
                ? std::ranges::any_of(expression.translations, matchesPreferences)
                : !expression.translations[language].content.isEmpty() && matchesPreferences(expression.translations[language]);
            const bool visible = matchesSearch && matchesLanguage &&
                (type == 0 || type == expression.expressionTypeId) &&
                (partOfSpeech == 0 || partOfSpeech == expression.partOfSpeechId);
            item->setHidden(!visible);
            hasMatches |= visible;
        }
        if (selected && selected->isHidden()) {
            table->clearSelection();
            table->setCurrentItem(nullptr);
        }
    }
    listMessage->setText(hasExpressions ? "Keine passenden Ausdrücke gefunden." : "Noch keine Ausdrücke vorhanden.");
    listMessage->setVisible(!hasMatches);
    loadSelection(refreshDetails);
}

void LanguageView::loadSelection(const bool reload, const bool edit) {
    const auto *item = table->selectedItems().value(0);
    const int id = item && !item->isHidden() ? item->data(0, IdRole).toInt() : 0;
    if (edit && selectedExpression && id == selectedId) {
        editExpression(*selectedExpression);
        return;
    }
    if (!reload && !edit && id == selectedId) {
        return;
    }
    selectedId = id;
    const int request = ++detailRequestId;
    selectedExpression.reset();
    if (id == 0) {
        details->hide();
        delete details->takeWidget();
        return;
    }

    auto *loading = detailLabel("Ausdruck wird geladen …", details, "fontCaption", "textSecondary");
    loading->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    loading->setMargin(Theme::metric("spaceLg"));
    details->setWidget(loading);
    details->show();

    apiClient.getExpression(id, *this, [this, request, loading, edit](std::optional<Expression> result) {
        if (request != detailRequestId) {
            return;
        }
        if (!result) {
            loading->setText("Ausdruck konnte nicht geladen werden.");
            return;
        }
        selectedExpression = std::move(result);
        renderDetails(*selectedExpression);
        if (edit) {
            editExpression(*selectedExpression);
        }
    });
}

void LanguageView::renderDetails(const Expression &expression) {
    auto *content = new QWidget;
    auto *fields = new QVBoxLayout(content);
    const int inset = Theme::metric("spaceMd");
    fields->setContentsMargins(inset, inset, inset, inset);
    fields->setSpacing(Theme::metric("spaceSm"));
    fields->setAlignment(Qt::AlignTop);
    content->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(content, &QWidget::customContextMenuRequested, this,
            [this, content, id = expression.id, meaningId = expression.meaningId](const QPoint &position) {
                showExpressionMenu(id, meaningId, content->mapToGlobal(position));
            });

    const auto meaning = std::ranges::find(data.meanings, expression.meaningId, &Meaning::id);
    if (meaning != data.meanings.end()) {
        const auto context = std::ranges::find(data.contexts, meaning->contextId, &LanguageContext::id);
        fields->addWidget(detailLabel(QString("%1 / %2").arg(context->name, meaning->title), content, "fontTitle"));
    }

    auto type = optionName(data.expressionTypes, expression.expressionTypeId);
    if (expression.partOfSpeechId != 0) {
        type += " · " + optionName(data.partsOfSpeech, expression.partOfSpeechId);
    }
    fields->addWidget(detailLabel(type, content, "fontCaption", "textSecondary"));
    if (!expression.explanation.isEmpty()) {
        fields->addWidget(detailLabel(expression.explanation, content));
    }

    for (std::size_t index = 0; index < expression.translations.size(); ++index) {
        const auto &translation = expression.translations[index];
        const bool hasContent = !translation.content.isEmpty();
        if (!hasContent && !translation.noDirectTranslation && translation.exampleSentence.isEmpty()
            && !translation.isFavorite) {
            continue;
        }
        addDivider(*fields, content);
        auto *language = new QVBoxLayout;
        language->setSpacing(Theme::metric("spaceXs"));
        auto *heading = new QHBoxLayout;
        auto *languageName = detailLabel(QString::fromUtf8(expressionLanguages[index].name), content,
                                         "fontCaption", "textSecondary");
        auto languageFont = languageName->font();
        languageFont.setWeight(Theme::fontWeight("fontWeightMedium"));
        languageName->setFont(languageFont);
        heading->addWidget(languageName, 1);
        if (translation.isFavorite) {
            auto *star = new QLabel(content);
            star->setPixmap(Icons::get(Icons::Star, Theme::color("textSecondary"))
                                .pixmap(QSize(IndicatorSize, IndicatorSize), content->devicePixelRatioF()));
            star->setToolTip("Favorit");
            star->setAccessibleName("Favorit");
            heading->addWidget(star);
        }
        language->addLayout(heading);

        if (hasContent) {
            auto *term = detailLabel(translation.content, content, "fontSection");
            auto font = term->font();
            font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
            font.setStrikeOut(translation.usageGoalId == AvoidUsage);
            term->setFont(font);
            term->setStyleSheet(QString("color: %1;").arg(usageColor(translation.usageGoalId).name()));
            language->addWidget(term);
        } else if (translation.noDirectTranslation) {
            language->addWidget(detailLabel("Keine direkte Übersetzung", content, "fontCaption", "textSecondary"));
        }
        if (!translation.exampleSentence.isEmpty()) {
            language->addWidget(detailLabel(translation.exampleSentence, content, "fontBody", "textSecondary"));
        }
        fields->addLayout(language);
    }
    details->setWidget(content);
}

void LanguageView::showNavigationMenu(QTreeWidget &tree, const QPoint &position) {
    const auto *item = tree.itemAt(position);
    const auto globalPosition = tree.viewport()->mapToGlobal(position);
    if (item) {
        const int id = item->data(0, IdRole).toInt();
        if (item->type() == ContextItem) {
            const auto context = std::ranges::find(data.contexts, id, &LanguageContext::id);
            showContextMenu(*context, globalPosition);
            return;
        }
        if (item->type() == MeaningItem) {
            const auto meaning = std::ranges::find(data.meanings, id, &Meaning::id);
            showMeaningMenu(*meaning, globalPosition);
            return;
        }
    }
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen", this, &LanguageView::createExpression);
    if (!item) {
        menu.addAction(Icons::get(Icons::Add), "Kontext erstellen", this, &LanguageView::createContext);
    }
    menu.exec(globalPosition);
}

void LanguageView::showTableMenu(const QPoint &position) {
    const auto globalPosition = table->viewport()->mapToGlobal(position);
    if (const auto *item = table->itemAt(position)) {
        showExpressionMenu(item->data(0, IdRole).toInt(), item->data(0, MeaningIdRole).toInt(), globalPosition);
        return;
    }
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen", this, &LanguageView::createExpression);
    menu.exec(globalPosition);
}

void LanguageView::showContextMenu(LanguageContext context, const QPoint &position) {
    QMenu menu(this);
    const auto *create = menu.addAction(Icons::get(Icons::Add), "Bedeutung erstellen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Kontext bearbeiten");
    auto *remove = menu.addAction(Icons::get(Icons::Delete), "Kontext löschen");
    if (std::ranges::any_of(data.meanings, [&context](const Meaning &meaning) {
            return meaning.contextId == context.id;
        })) {
        menu.setToolTipsVisible(true);
        remove->setToolTip("Zuerst die Bedeutungen verschieben oder löschen.");
        remove->setEnabled(false);
    }
    const auto *action = menu.exec(position);
    if (action == create) {
        editMeaning({0, context.id, {}});
    } else if (action == edit) {
        editContext(context.id, context.name);
    } else if (action == remove && QMessageBox::question(
                   this, "Kontext löschen", "Diesen Kontext löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteLanguageContext(context.id);
    }
}

void LanguageView::showExpressionMenu(const int id, const int meaningId, const QPoint &position) {
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Ausdruck bearbeiten");
    const auto *assign = menu.addAction("Zuordnung ändern");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Ausdruck löschen");
    const auto *action = menu.exec(position);
    if (action == edit) {
        if (selectedExpression && selectedExpression->id == id) {
            editExpression(*selectedExpression);
        } else {
            apiClient.getExpression(id, *this, [this](std::optional<Expression> result) {
                if (result) {
                    editExpression(std::move(*result));
                }
            });
        }
    } else if (action == assign) {
        changeAssignment(id, meaningId);
    } else if (action == remove && QMessageBox::question(
                   this, "Ausdruck löschen", "Diesen Ausdruck löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteExpression(id);
    }
}

void LanguageView::showMeaningMenu(Meaning meaning, const QPoint &position) {
    QMenu menu(this);
    const auto *create = menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bedeutung bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Bedeutung löschen");
    const auto *action = menu.exec(position);
    if (action == create) {
        Expression expression{};
        expression.meaningId = meaning.id;
        editExpression(std::move(expression));
    } else if (action == edit) {
        editMeaning(std::move(meaning));
    } else if (action == remove && QMessageBox::question(
                   this, "Bedeutung löschen", "Diese Bedeutung löschen? Ihre Ausdrücke bleiben ohne Zuordnung erhalten.",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteMeaning(meaning.id);
    }
}

void LanguageView::editContext(const int id, const QString &name) {
    const auto result = showTextInputDialog(this, id == 0 ? "Kontext erstellen" : "Kontext bearbeiten",
                                            "Name", id == 0 ? "Erstellen" : "Speichern", name);
    if (result && !result->trimmed().isEmpty()) {
        apiClient.saveLanguageContext(id, result->trimmed());
    }
}

void LanguageView::editMeaning(Meaning meaning) {
    QDialog dialog(this);
    dialog.setWindowTitle(meaning.id == 0 ? "Bedeutung erstellen" : "Bedeutung bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *context = new QComboBox(&dialog);
    addContexts(*context, data);
    context->setCurrentIndex(context->findData(meaning.contextId));
    form->addRow("Kontext", context);
    auto *title = new QLineEdit(meaning.title, &dialog);
    form->addRow("Titel", title);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(meaning.id == 0 ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [&] {
        save->setEnabled(context->currentIndex() >= 0 && !title->text().trimmed().isEmpty());
    };
    connect(context, &QComboBox::currentIndexChanged, &dialog, updateSave);
    connect(title, &QLineEdit::textChanged, &dialog, updateSave);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    updateSave();
    title->setFocus();
    if (execDialog(dialog) == QDialog::Accepted) {
        apiClient.saveMeaning(meaning.id, context->currentData().toInt(), title->text().trimmed());
    }
}

void LanguageView::changeAssignment(const int id, const int meaningId) {
    QDialog dialog(this);
    dialog.setWindowTitle("Zuordnung ändern");
    auto *form = new QFormLayout(&dialog);
    auto *meaning = new QComboBox(&dialog);
    meaning->addItem("Nicht zugeordnet", 0);
    addMeanings(*meaning, data);
    meaning->setCurrentIndex(std::max(0, meaning->findData(meaningId)));
    form->addRow("Bedeutung", meaning);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) == QDialog::Accepted && meaning->currentData().toInt() != meaningId) {
        apiClient.updateExpressionMeaning(id, meaning->currentData().toInt());
    }
}

void LanguageView::editExpression(Expression expression) {
    QDialog dialog(this);
    dialog.setWindowTitle(expression.id == 0 ? "Ausdruck erstellen" : "Ausdruck bearbeiten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *type = new QComboBox(&dialog);
    addOptions(*type, data.expressionTypes);
    type->setCurrentIndex(type->findData(expression.expressionTypeId));
    form->addRow("Ausdruckstyp", type);

    auto *partOfSpeech = new QComboBox(&dialog);
    partOfSpeech->addItem("Wortart auswählen", 0);
    addOptions(*partOfSpeech, data.partsOfSpeech);
    partOfSpeech->setCurrentIndex(partOfSpeech->findData(expression.partOfSpeechId));
    form->addRow("Wortart", partOfSpeech);

    auto *meaning = new QComboBox(&dialog);
    meaning->addItem("Ohne Bedeutung", 0);
    if (!data.contexts.empty()) {
        meaning->addItem("Neue Bedeutung erstellen", NewMeaning);
    }
    addMeanings(*meaning, data);
    meaning->setCurrentIndex(std::max(0, meaning->findData(expression.meaningId)));
    form->addRow("Bedeutung", meaning);
    auto *newTitle = new QLineEdit(&dialog);
    form->addRow("Titel der Bedeutung", newTitle);
    auto *newContext = new QComboBox(&dialog);
    newContext->addItem("Kontext auswählen", 0);
    addContexts(*newContext, data);
    form->addRow("Kontext der Bedeutung", newContext);

    auto *explanation = new QPlainTextEdit(expression.explanation, &dialog);
    explanation->setFixedHeight(explanation->fontMetrics().lineSpacing() * 3 + Theme::metric("spaceSm"));
    form->addRow("Erklärung auf Deutsch", explanation);

    struct TranslationFields {
        QLineEdit *content;
        QPlainTextEdit *example;
        QCheckBox *noDirectTranslation;
        QComboBox *usageGoal;
        QCheckBox *favorite;
    };
    std::array<TranslationFields, std::size(expressionLanguages)> translations;
    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName("expressionTabs");
    tabs->tabBar()->setObjectName("expressionTabBar");
    tabs->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    tabs->setStyleSheet(Theme::style(R"(
        QTabWidget#expressionTabs::pane { border: none; }
        QTabBar#expressionTabBar::tab {
            background: transparent;
            border: none;
            border-bottom: ${accentBorderWidth}px solid transparent;
            color: ${textSecondary};
            padding: ${spaceXs}px ${spaceMd}px;
        }
        QTabBar#expressionTabBar::tab:hover,
        QTabBar#expressionTabBar::tab:selected { color: ${textPrimary}; }
        QTabBar#expressionTabBar::tab:selected { border-bottom-color: ${borderFocus}; }
    )"));
    for (std::size_t index = 0; index < translations.size(); ++index) {
        const auto &initial = expression.translations[index];
        auto *page = new QWidget(tabs);
        auto *fields = new QFormLayout(page);
        auto &[content, example, missing, goal, favorite] = translations[index];
        content = new QLineEdit(initial.content, page);
        example = new QPlainTextEdit(initial.exampleSentence, page);
        example->setFixedHeight(example->fontMetrics().lineSpacing() * 3 + Theme::metric("spaceSm"));
        missing = new QCheckBox("Keine direkte Übersetzung", page);
        missing->setChecked(initial.noDirectTranslation);
        goal = new QComboBox(page);
        addOptions(*goal, data.usageGoals);
        goal->setCurrentIndex(goal->findData(initial.usageGoalId));
        favorite = new QCheckBox("Favorit", page);
        favorite->setChecked(initial.isFavorite);
        fields->addRow("Ausdruck", content);
        fields->addRow(missing);
        fields->addRow("Beispielsatz", example);
        fields->addRow("Sprachgebrauchsziel", goal);
        fields->addRow(favorite);
        tabs->addTab(page, QString::fromUtf8(expressionLanguages[index].name));
        if (expression.id != 0 && !initial.content.isEmpty() &&
            expression.translations[tabs->currentIndex()].content.isEmpty()) {
            tabs->setCurrentIndex(static_cast<int>(index));
        }
    }
    layout->addWidget(tabs);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);

    const auto updateForm = [&] {
        const bool word = type->currentData().toInt() == WordExpressionTypeId;
        const bool createMeaning = meaning->currentData().toInt() == NewMeaning;
        const bool resize = form->isRowVisible(partOfSpeech) != word || form->isRowVisible(newTitle) != createMeaning;
        form->setRowVisible(partOfSpeech, word);
        form->setRowVisible(newTitle, createMeaning);
        form->setRowVisible(newContext, createMeaning);
        if (resize && dialog.isVisible()) {
            dialog.adjustSize();
        }

        bool hasContent = false;
        for (const auto &fields : translations) {
            const bool filled = !fields.content->text().trimmed().isEmpty();
            hasContent |= filled;
            fields.noDirectTranslation->setEnabled(!filled);
            if (filled) {
                fields.noDirectTranslation->setChecked(false);
            }
        }
        save->setEnabled(hasContent && (!word || partOfSpeech->currentData().toInt() != 0) &&
                         (!createMeaning || (!newTitle->text().trimmed().isEmpty() && newContext->currentIndex() > 0)));
    };
    for (auto *combo : {type, partOfSpeech, meaning, newContext}) {
        connect(combo, &QComboBox::currentIndexChanged, &dialog, updateForm);
    }
    connect(newTitle, &QLineEdit::textChanged, &dialog, updateForm);
    for (const auto &fields : translations) {
        connect(fields.content, &QLineEdit::textChanged, &dialog, updateForm);
    }
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const int meaningId = meaning->currentData().toInt();
        expression.meaningId = meaningId == NewMeaning ? 0 : meaningId;
        expression.expressionTypeId = type->currentData().toInt();
        expression.partOfSpeechId = expression.expressionTypeId == WordExpressionTypeId ? partOfSpeech->currentData().toInt() : 0;
        expression.explanation = explanation->toPlainText().trimmed();
        for (std::size_t index = 0; index < translations.size(); ++index) {
            const auto &fields = translations[index];
            expression.translations[index] = {
                .content = fields.content->text().trimmed(),
                .exampleSentence = fields.example->toPlainText().trimmed(),
                .noDirectTranslation = fields.noDirectTranslation->isChecked(),
                .usageGoalId = fields.usageGoal->currentData().toInt(),
                .isFavorite = fields.favorite->isChecked()
            };
        }

        dialog.setEnabled(false);
        apiClient.saveExpression(expression, meaningId == NewMeaning ? newTitle->text().trimmed() : QString{},
                                 meaningId == NewMeaning ? newContext->currentData().toInt() : 0,
                                 [editor = QPointer(&dialog)](const bool success) {
            if (editor) {
                editor->setEnabled(true);
                if (success) {
                    editor->accept();
                }
            }
        });
    });
    prepareFormDialog(dialog, *buttons);
    layout->setSpacing(Theme::metric("spaceSm"));
    form->setVerticalSpacing(Theme::metric("spaceXs"));
    for (int index = 0; index < tabs->count(); ++index) {
        auto *fields = tabs->widget(index)->layout();
        fields->setContentsMargins(0, Theme::metric("spaceSm"), 0, 0);
        fields->setSpacing(Theme::metric("spaceXs"));
    }
    updateForm();
    dialog.adjustSize();
    translations[tabs->currentIndex()].content->setFocus();
    execDialog(dialog);
}
