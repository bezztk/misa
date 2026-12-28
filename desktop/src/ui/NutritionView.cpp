#include "NutritionView.h"

#include "ListUi.h"
#include "MediaImages.h"
#include "RecipeDialog.h"
#include "SoundFeedback.h"
#include "Theme.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int SubtitleRole = Qt::UserRole;
constexpr int IdRole = Qt::UserRole + 1;
constexpr int ServingsRole = Qt::UserRole + 2;
constexpr int RecipesTab = 1;

QString formatAmount(const std::optional<double> value, const QString &unit, const int precision) {
    return value ? germanUiLocale().toString(*value, 'g', precision) + " " + unit : QStringLiteral("–");
}

QString servingCount(const int servings) {
    return servings == 1 ? QStringLiteral("1 Portion") : QStringLiteral("%1 Portionen").arg(servings);
}

template<typename Summary>
QString macroSummary(const Summary &summary) {
    return QStringLiteral("%1 · Protein %2 · Fett %3 · Kohlenhydrate %4")
        .arg(formatAmount(summary.kilocalories, "kcal", 4), formatAmount(summary.protein, "g", 4),
             formatAmount(summary.fat, "g", 4), formatAmount(summary.carbohydrates, "g", 4));
}

class NutritionListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 52};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);

        const int inset = Theme::metric("spaceXl");
        const int padding = Theme::metric("spaceXs");
        auto line = option.rect.adjusted(inset, padding, -inset, -padding);
        line.setHeight(line.height() / 2);
        auto captionFont = option.font;
        captionFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics captionMetrics(captionFont);
        auto titleLine = line;
        if (const auto servings = index.data(ServingsRole).toString(); !servings.isEmpty()) {
            const int width = qMin(captionMetrics.horizontalAdvance(servings), line.width() / 2);
            auto servingLine = line;
            servingLine.setLeft(line.right() - width + 1);
            painter->setFont(captionFont);
            painter->setPen(Theme::color("textSecondary"));
            painter->drawText(servingLine, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                              captionMetrics.elidedText(servings, Qt::ElideRight, width));
            titleLine.setRight(servingLine.left() - Theme::metric("spaceSm"));
        }

        auto titleFont = option.font;
        titleFont.setPixelSize(Theme::metric("fontBody"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(titleFont);
        painter->setPen(option.palette.text().color());
        const auto title = QFontMetrics(titleFont).elidedText(index.data().toString(), Qt::ElideRight, titleLine.width());
        painter->drawText(titleLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, title);

        line.translate(0, line.height());
        painter->setFont(captionFont);
        painter->setPen(Theme::color("textSecondary"));
        const auto subtitle = captionMetrics.elidedText(
            index.data(SubtitleRole).toString(), Qt::ElideRight, line.width()
        );
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, subtitle);
        painter->restore();
    }
};

QLabel *detailLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

void addListEntry(QListWidget &list, const int id, const QString &name, const QString &subtitle, const int selectedId,
                  const QString &servings = {}) {
    auto *item = new QListWidgetItem(name, &list);
    item->setData(IdRole, id);
    item->setData(SubtitleRole, subtitle);
    item->setData(ServingsRole, servings);
    const auto title = servings.isEmpty() ? name : name + " · " + servings;
    item->setData(Qt::AccessibleTextRole, title + "\n" + subtitle);
    item->setToolTip(subtitle);
    if (id == selectedId) list.setCurrentItem(item);
}

QString valueExplanation(const FoodComponent &component) {
    const auto &marker = component.valueMarker;
    if (marker == "TR") return QStringLiteral("Spuren");
    if (marker == "<LOD") return QStringLiteral("Unter der Nachweisgrenze");
    if (marker == "<LOQ") return QStringLiteral("Unter der Bestimmungsgrenze");
    if (marker == "<LOD or <LOQ") return QStringLiteral("Unter der Nachweis- oder Bestimmungsgrenze");
    return QStringLiteral("Kein Mess- oder Zahlenwert angegeben");
}

struct NutrientValue {
    QString primary;
    QString total;
    QString explanation;
};

NutrientValue nutrientValue(const FoodComponent &component, bool, const int precision) {
    const bool hasMarker = !component.valueMarker.isEmpty() && component.valueMarker != "-";
    return {
        hasMarker ? component.valueMarker : formatAmount(component.amountPer100g, component.unit, precision),
        {},
        component.amountPer100g ? QString{} : valueExplanation(component),
    };
}

NutrientValue nutrientValue(const RecipeNutrient &component, const bool showTotal, const int precision) {
    return {
        formatAmount(component.amountPerServing, component.unit, precision),
        showTotal && component.amountTotal ?
            QStringLiteral("(%1)").arg(formatAmount(component.amountTotal, component.unit, precision)) : QString{},
        component.amountPerServing ? QString{} : QStringLiteral("Für dieses Rezept fehlen vollständige BLS-Zahlenwerte."),
    };
}

QLabel *amountLabel(const NutrientValue &value, QWidget *parent) {
    auto *label = detailLabel(value.primary, parent);
    if (!value.explanation.isEmpty()) {
        label->setToolTip(value.explanation);
        label->setAccessibleDescription(value.explanation);
    }
    return label;
}

void addNutrient(QVBoxLayout &layout, const QString &name, const NutrientValue &value) {
    auto *row = new QFrame(layout.parentWidget());
    row->setObjectName("nutritionNutrientRow");
    auto *line = new QHBoxLayout(row);
    const int horizontal = Theme::metric("spaceMd");
    const int vertical = Theme::metric("spaceXs");
    line->setContentsMargins(horizontal, vertical, horizontal, vertical);
    line->setSpacing(horizontal);

    line->addWidget(detailLabel(name, row), 1);
    auto *amount = amountLabel(value, row);
    amount->setWordWrap(false);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->addWidget(amount);
    if (!value.total.isEmpty()) {
        auto *total = detailLabel(value.total, row);
        total->setWordWrap(false);
        total->setObjectName("nutritionSummaryCaption");
        line->addWidget(total, 0, Qt::AlignRight | Qt::AlignVCenter);
    }
    layout.addWidget(row);
}

template<typename Component>
QFrame *nutrientGroup(QWidget *parent, const QString &name,
                      const std::vector<const Component *> &components, const bool showTotal) {
    auto *card = new QFrame(parent);
    card->setObjectName("nutritionGroup");
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *heading = new QPushButton(name, card);
    heading->setObjectName("nutritionGroupHeading");
    heading->setCheckable(true);
    heading->setChecked(true);
    heading->setIcon(heading->style()->standardIcon(QStyle::SP_ArrowDown));
    layout->addWidget(heading);

    auto *body = new QWidget(card);
    auto *rows = new QVBoxLayout(body);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    for (const auto *component : components) {
        addNutrient(*rows, component->nameDe, nutrientValue(*component, showTotal, 15));
    }
    layout->addWidget(body);
    QObject::connect(heading, &QPushButton::toggled, body, [heading, body](const bool expanded) {
        heading->setIcon(heading->style()->standardIcon(expanded ? QStyle::SP_ArrowDown : QStyle::SP_ArrowRight));
        body->setVisible(expanded);
    });
    return card;
}

template<typename Component>
void addOverview(QVBoxLayout &layout, const std::vector<Component> &components, const bool showTotal) {
    const struct {
        const char *code;
        const char *label;
        bool followedBySeparator = false;
    } metrics[] = {
        {"ENERCC", "Energie", true},
        {"PROT625", "Protein"},
        {"FAT", "Fett"},
        {"CHO", "Kohlenhydrate"},
        {"FIBT", "Ballaststoffe"},
    };

    auto *overview = new QWidget(layout.parentWidget());
    overview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    auto *row = new QHBoxLayout(overview);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(Theme::metric("spaceSm"));
    auto captionFont = overview->font();
    captionFont.setPixelSize(Theme::metric("fontCaption"));
    const int columnWidth = QFontMetrics(captionFont).horizontalAdvance(QStringLiteral("Kohlenhydrate"))
        + Theme::metric("spaceXs");

    for (const auto &[code, label, followedBySeparator] : metrics) {
        const auto component = std::ranges::find_if(components, [code](const auto &entry) {
            return entry.code == QLatin1String(code);
        });
        auto *column = new QWidget(overview);
        column->setMinimumWidth(columnWidth);
        column->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
        auto *texts = new QVBoxLayout(column);
        texts->setContentsMargins(0, 0, 0, 0);
        texts->setSpacing(Theme::metric("spaceTight"));

        const auto amounts = component == components.end() ? NutrientValue{QStringLiteral("–"), {}, {}}
                                                            : nutrientValue(*component, showTotal, 4);
        auto *value = amountLabel(amounts, column);
        value->setObjectName("nutritionSummaryValue");
        value->setAlignment(Qt::AlignCenter);
        texts->addWidget(value);
        if (showTotal) {
            auto *total = detailLabel(amounts.total, column);
            total->setObjectName("nutritionSummaryCaption");
            total->setAlignment(Qt::AlignCenter);
            texts->addWidget(total);
        }

        auto *caption = detailLabel(QString::fromLatin1(label), column);
        caption->setObjectName("nutritionSummaryCaption");
        caption->setAlignment(Qt::AlignCenter);
        texts->addWidget(caption);

        row->addWidget(column, 1, Qt::AlignVCenter);
        if (followedBySeparator) {
            auto *separator = new QFrame(overview);
            separator->setObjectName("nutritionSummarySeparator");
            separator->setFixedSize(Theme::metric("borderWidth"), Theme::metric("spaceXl"));
            row->addWidget(separator, 0, Qt::AlignVCenter);
        }
    }
    layout.addWidget(overview);
}

template<typename Component>
void addNutrientGroups(QVBoxLayout &layout, const std::vector<Component> &components, const bool showTotal) {
    QMap<QString, std::vector<const Component *>> groups;
    for (const auto &component : components) {
        for (const auto &membership : component.groups) {
            groups[membership.nameDe].push_back(&component);
        }
    }
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        layout.addWidget(nutrientGroup(layout.parentWidget(), group.key(), group.value(), showTotal));
    }
}

struct DetailPage {
    QWidget *content;
    QVBoxLayout *heading;
    QVBoxLayout *body;
};

DetailPage createDetailPage(const QString &name) {
    auto *content = new QWidget;
    content->setObjectName("nutritionDetailContent");
    content->setAttribute(Qt::WA_StyledBackground);
    content->setStyleSheet(Theme::style(Theme::nutritionDetail));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setSizeConstraint(QLayout::SetMinimumSize);

    const int inset = Theme::metric("spaceLg");
    auto *header = new QFrame(content);
    header->setObjectName("nutritionHeader");
    header->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *heading = new QVBoxLayout(header);
    heading->setContentsMargins(inset, inset, inset, inset);
    heading->setSpacing(Theme::metric("spaceXs"));
    auto *title = detailLabel(name, header);
    title->setObjectName("nutritionTitle");
    heading->addWidget(title);
    layout->addWidget(header);

    auto *body = new QWidget(content);
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(inset, inset, inset, inset);
    bodyLayout->setSpacing(Theme::metric("spaceMd"));
    layout->addWidget(body, 1);
    return {content, heading, bodyLayout};
}
}

NutritionView::NutritionView(ApiClient &apiClient, QWidget *parent) : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter, 1);
    auto *catalog = new QWidget(splitter);
    auto *catalogLayout = new QVBoxLayout(catalog);
    catalogLayout->setContentsMargins(0, 0, 0, 0);
    catalogLayout->setSpacing(0);

    tabs = new FeedbackTabBar(catalog);
    tabs->setStyleSheet(Theme::style(Theme::sectionTabs));
    tabs->setAccessibleName("Ernährung");
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->addTab("Lebensmittel");
    tabs->addTab("Rezepte");
    catalogLayout->addWidget(tabs);
    auto *divider = new QWidget(catalog);
    divider->setFixedHeight(Theme::metric("borderWidth"));
    divider->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    catalogLayout->addWidget(divider);

    auto *pages = new QStackedWidget(catalog);
    auto *foodPage = new QWidget(pages);
    auto *recipePage = new QWidget(pages);
    foods = createCatalog(*foodPage, "Lebensmittel");
    recipes = createCatalog(*recipePage, "Rezepte");
    pages->addWidget(foodPage);
    pages->addWidget(recipePage);
    catalogLayout->addWidget(pages, 1);
    splitter->addWidget(catalog);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Lebensmitteldetails");
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->horizontalScrollBar()->setProperty("nativeScrolling", true);
    detail->verticalScrollBar()->setProperty("nativeScrolling", true);
    splitter->addWidget(detail);
    detail->hide();

    connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);
    connect(tabs, &QTabBar::currentChanged, this, &NutritionView::switchCatalog);
    connect(foods.search, &QLineEdit::textChanged, this, &NutritionView::loadFoods);
    connect(recipes.search, &QLineEdit::textChanged, this, &NutritionView::loadRecipes);

    const auto activateFood = [this](const QListWidgetItem *item) {
        const int id = item->data(IdRole).toInt();
        if (id != selectedFoodId) selectFood(id);
    };
    connect(foods.list, &QListWidget::itemClicked, this, activateFood);
    connect(foods.list, &QListWidget::itemActivated, this, activateFood);
    const auto activateRecipe = [this](const QListWidgetItem *item) {
        const int id = item->data(IdRole).toInt();
        if (id != selectedRecipeId) selectRecipe(id);
    };
    connect(recipes.list, &QListWidget::itemClicked, this, activateRecipe);
    connect(recipes.list, &QListWidget::itemActivated, this, activateRecipe);
    recipes.list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(recipes.list, &QListWidget::customContextMenuRequested, this, &NutritionView::showRecipeMenu);
    loadFoods();
}

NutritionView::Catalog NutritionView::createCatalog(QWidget &page, const QString &name) {
    auto *layout = new QVBoxLayout(&page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *toolbar = new QHBoxLayout;
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    layout->addLayout(toolbar);
    auto *search = addSearchField(*toolbar, name + " suchen");

    auto *count = new QLabel(&page);
    count->setContentsMargins(horizontal, 0, horizontal, vertical);
    layout->addWidget(count);

    auto *list = new QListWidget(&page);
    list->setAccessibleName(name);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setItemDelegate(new NutritionListDelegate(list));
    layout->addWidget(list, 1);
    return {search, list, count};
}

void NutritionView::switchCatalog() {
    clearDetail();
    if (tabs->currentIndex() == RecipesTab) {
        detail->setAccessibleName("Rezeptdetails");
        loadRecipes();
        if (selectedRecipeId) selectRecipe(selectedRecipeId);
    } else {
        detail->setAccessibleName("Lebensmitteldetails");
        if (selectedFoodId) selectFood(selectedFoodId);
    }
}

void NutritionView::loadFoods() {
    foods.list->clear();
    foods.count->setText("0 Lebensmittel");
    apiClient.getFoods(foods.search->text().trimmed(), *this, [this, request = ++foodListRequestId](auto entries) {
        if (request != foodListRequestId) return;
        if (!entries) {
            foods.count->setText("0 Lebensmittel · Laden fehlgeschlagen");
            return;
        }
        foods.count->setText(QStringLiteral("%1 Lebensmittel").arg(entries->size()));
        for (const auto &food : *entries) {
            addListEntry(*foods.list, food.id, food.name, macroSummary(food), selectedFoodId);
        }
    });
}

void NutritionView::loadRecipes() {
    recipes.list->clear();
    recipes.count->setText("Rezepte werden geladen …");
    apiClient.getRecipes(recipes.search->text().trimmed(), *this, [this, request = ++recipeListRequestId](auto entries) {
        if (request != recipeListRequestId) return;
        if (!entries) {
            recipes.count->setText("Rezepte konnten nicht geladen werden.");
            return;
        }
        recipes.count->setText(entries->size() == 1 ? QStringLiteral("1 Rezept")
            : QStringLiteral("%1 Rezepte").arg(entries->size()));
        for (const auto &recipe : *entries) {
            addListEntry(*recipes.list, recipe.id, recipe.name, macroSummary(recipe), selectedRecipeId,
                         servingCount(recipe.servings));
        }
    });
}

void NutritionView::clearDetail() {
    ++detailRequestId;
    if (auto *previous = detail->takeWidget()) previous->deleteLater();
}

void NutritionView::openDetail(QWidget *content) {
    clearDetail();
    if (detail->isHidden()) {
        detail->show();
        const int width = splitter->width();
        splitter->setSizes({width * 2 / 5, width * 3 / 5});
    }
    detail->setWidget(content);
}

void NutritionView::selectFood(const int foodId) {
    selectedFoodId = foodId;
    openDetail(new QLabel("Lebensmitteldetails werden geladen …"));
    apiClient.getFoodDetails(foodId, *this, [this, request = detailRequestId](auto food) {
        if (request != detailRequestId) return;
        if (!food) {
            selectedFoodId = 0;
            openDetail(new QLabel("Lebensmitteldetails konnten nicht geladen werden."));
            return;
        }
        showFoodDetails(*food);
    });
}

void NutritionView::selectRecipe(const int recipeId) {
    selectedRecipeId = recipeId;
    openDetail(new QLabel("Rezeptdetails werden geladen …"));
    apiClient.getRecipeDetails(recipeId, *this, [this, request = detailRequestId](auto recipe) {
        if (request != detailRequestId) return;
        if (!recipe) {
            selectedRecipeId = 0;
            openDetail(new QLabel("Rezeptdetails konnten nicht geladen werden."));
            return;
        }
        showRecipeDetails(*recipe);
    });
}

void NutritionView::createRecipe() {
    tabs->setCurrentIndex(RecipesTab);
    showRecipeEditor({});
}

void NutritionView::showRecipeMenu(const QPoint &position) {
    const auto *item = recipes.list->itemAt(position);
    if (!item || recipeActionPending) return;
    const int id = item->data(IdRole).toInt();
    const auto name = item->text();
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Rezept bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Rezept löschen");
    const auto *selected = menu.exec(recipes.list->viewport()->mapToGlobal(position));
    if (selected == edit) {
        editRecipe(id);
    } else if (selected == remove) {
        deleteRecipe(id, name);
    }
}

void NutritionView::editRecipe(const int id) {
    recipeActionPending = true;
    apiClient.getRecipeDetails(id, *this, [this](auto recipe) {
        recipeActionPending = false;
        if (!isVisible() || tabs->currentIndex() != RecipesTab) return;
        if (recipe) {
            showRecipeEditor(std::move(*recipe));
        } else {
            QMessageBox::warning(this, "Rezept bearbeiten", "Das Rezept konnte nicht geladen werden.");
        }
    });
}

void NutritionView::showRecipeEditor(RecipeDetails recipe) {
    if (const auto saved = showRecipeDialog(this, apiClient, std::move(recipe))) {
        selectRecipe(*saved);
        loadRecipes();
    }
}

void NutritionView::deleteRecipe(const int id, const QString &name) {
    const auto answer = QMessageBox::question(this, "Rezept löschen",
        QStringLiteral("„%1“ löschen?").arg(name), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) return;
    recipeActionPending = true;
    apiClient.deleteRecipe(id, *this, [this, id](const bool success) {
        recipeActionPending = false;
        if (!success) {
            QMessageBox::warning(this, "Rezept löschen", "Das Rezept konnte nicht gelöscht werden.");
            return;
        }
        if (selectedRecipeId == id) {
            selectedRecipeId = 0;
            if (tabs->currentIndex() == RecipesTab) clearDetail();
        }
        loadRecipes();
    });
}

void NutritionView::showFoodDetails(const FoodDetails &food) {
    const auto page = createDetailPage(food.nameDe);
    if (!food.note.isEmpty()) {
        page.heading->addWidget(detailLabel(food.note, page.heading->parentWidget()));
    }
    addOverview(*page.body, food.components, false);
    addNutrientGroups(*page.body, food.components, false);
    page.body->addStretch(1);
    openDetail(page.content);
}

void NutritionView::showRecipeDetails(const RecipeDetails &recipe) {
    const auto page = createDetailPage(recipe.recipe.name);
    auto *header = page.heading->parentWidget();
    const int id = recipe.recipe.mediaAssetId;
    if (id) {
        auto *image = new MediaImage(header, Qt::KeepAspectRatio);
        image->setFixedSize(224, 144);
        image->setTransparentBackground();
        image->setAccessibleName("Rezeptbild vergrößern");
        image->setEnabled(false);
        page.heading->addWidget(image, 0, Qt::AlignLeft);
        apiClient.getMediaThumbnail(id, *image, [image](const QPixmap &pixmap) {
            if (!pixmap.isNull()) {
                image->setPixmap(pixmap);
                image->setEnabled(true);
            }
        });
        connect(image, &MediaImage::clicked, page.content, [this, id] { showMediaAssetImage(this, apiClient, id); });
    }
    page.heading->addWidget(detailLabel(QStringLiteral("%1 · Gesamtgewicht %2")
        .arg(servingCount(recipe.recipe.servings), formatAmount(recipe.totalWeightGrams, "g", 15)), header));

    auto *body = page.body->parentWidget();
    auto *basis = detailLabel("Nährwerte pro Portion", body);
    basis->setObjectName("nutritionSummaryCaption");
    page.body->addWidget(basis);
    const bool showTotal = recipe.recipe.servings > 1;
    addOverview(*page.body, recipe.components, showTotal);

    auto *ingredientCard = new QFrame(body);
    ingredientCard->setObjectName("nutritionGroup");
    auto *ingredients = new QVBoxLayout(ingredientCard);
    ingredients->setContentsMargins(0, 0, 0, 0);
    ingredients->setSpacing(0);
    auto *heading = detailLabel("Zutaten", ingredientCard);
    heading->setObjectName("nutritionSectionHeading");
    ingredients->addWidget(heading);
    if (recipe.ingredients.empty()) {
        addNutrient(*ingredients, "Keine Zutaten", {});
    }
    for (const auto &ingredient : recipe.ingredients) {
        addNutrient(*ingredients, ingredient.name, {formatAmount(ingredient.weightGrams, "g", 15), {}, {}});
    }
    page.body->addWidget(ingredientCard);

    addNutrientGroups(*page.body, recipe.components, showTotal);
    page.body->addStretch(1);
    openDetail(page.content);
}
