#include "ShoppingView.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "ProductCategoryPaths.h"
#include "ProductEditDialog.h"
#include "ProductSourcesDialog.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmapCache>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr int productImageWidth = 112;
constexpr int productImageHeight = 80;

QString productThumbnailKey(const int productId) {
    return QString("product-thumbnail:%1").arg(productId);
}

class ListRow final : public QWidget {
public:
    explicit ListRow(QVBoxLayout &list, const bool indented = false) : QWidget(list.parentWidget()) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        separator = new QWidget(this);
        separator->setFixedHeight(Theme::metric("borderWidth"));
        separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
        separator->setVisible(list.count() != 0);
        layout->addWidget(separator);

        content = new QHBoxLayout;
        const int inset = Theme::metric("spaceMd");
        const int padding = Theme::metric("spaceXs");
        content->setContentsMargins(indented ? inset * 2 : inset, padding, inset, padding);
        content->setSpacing(Theme::metric("spaceSm"));
        layout->addLayout(content);
        list.addWidget(this);
    }

    QHBoxLayout &body() const { return *content; }

    void setSeparated(const bool separated) { separator->setVisible(separated); }

    void setCatalogMinimumHeight() {
        auto policy = separator->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        separator->setSizePolicy(policy);
        setMinimumHeight(productImageHeight + 2 * Theme::metric("spaceXs") + separator->height());
    }

    void addSection(QLayout *section) { static_cast<QVBoxLayout *>(layout())->addLayout(section); }

    void setHoverActions(QWidget *actions) {
        hoverActions = actions;
        actions->setVisible(underMouse());
        auto policy = actions->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        actions->setSizePolicy(policy);
        content->addWidget(actions);
    }

protected:
    bool event(QEvent *event) override {
        if (hoverActions && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
            hoverActions->setVisible(event->type() == QEvent::Enter);
        }
        return QWidget::event(event);
    }

private:
    QHBoxLayout *content;
    QWidget *separator;
    QWidget *hoverActions = nullptr;
};

QVBoxLayout *addRows(QVBoxLayout &page, const QString &name) {
    auto *scroll = new QScrollArea(page.parentWidget());
    scroll->setAccessibleName(name);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *content = new QWidget(scroll);
    auto *rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    rows->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    page.addWidget(scroll, 1);
    return rows;
}

void clearRows(QVBoxLayout &list) {
    while (auto *item = list.takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

QLabel *messageLabel(QVBoxLayout &layout, const QString &text = {}) {
    auto *label = new QLabel(text, layout.parentWidget());
    label->setContentsMargins(Theme::metric("spaceMd"), 0, Theme::metric("spaceMd"), 0);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->hide();
    layout.addWidget(label);
    return label;
}

void showMessage(QLabel &label, const QString &text) {
    label.setText(text);
    label.show();
}

QLabel *rowLabel(QWidget *parent, const QString &text, const char *style) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style(style));
    return label;
}

void appendCatalogSources(ListRow &row, const std::vector<ProductSource> &sources) {
    if (sources.empty()) {
        return;
    }
    auto *list = new QVBoxLayout;
    list->setContentsMargins(Theme::metric("spaceMd"), 0, Theme::metric("spaceMd"), Theme::metric("spaceXs"));
    list->setSpacing(Theme::metric("spaceTight"));
    row.addSection(list);

    const int iconSize = Theme::iconSize("iconSmall").width();
    for (const auto &source : sources) {
        auto *line = new QHBoxLayout;
        line->setSpacing(Theme::metric("spaceSm"));
        list->addLayout(line);
        line->addWidget(new QLabel("•", &row), 0, Qt::AlignTop);

        const auto name = source.name.isEmpty() ? source.url : source.name;
        auto *label = new QLabel(&row);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        if (source.url.isEmpty()) {
            label->setTextFormat(Qt::PlainText);
            label->setText(name);
        } else {
            label->setTextFormat(Qt::RichText);
            label->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
            label->setOpenExternalLinks(true);
            label->setToolTip(source.url.toHtmlEscaped());
            label->setText(QString("<a href=\"%1\" style=\"color: %2;\">%3&nbsp;<img src=\"%4\" width=\"%5\" height=\"%5\"></a>")
                               .arg(source.url.toHtmlEscaped(), Theme::color("textPrimary").name(),
                                    name.toHtmlEscaped(), QString::fromLatin1(Icons::Open.path),
                                    QString::number(iconSize)));
        }
        line->addWidget(label, 1, Qt::AlignVCenter);
        if (!source.price.isEmpty()) {
            auto *price = new QLabel(euroPrice(source.price), &row);
            price->setTextFormat(Qt::PlainText);
            price->setObjectName("productPrice");
            line->addWidget(price, 0, Qt::AlignTop);
        }
    }
}

bool matchesProduct(const Product &product, const QString &query) {
    return product.name.contains(query, Qt::CaseInsensitive)
        || product.brand.contains(query, Qt::CaseInsensitive);
}

int treeCategoryId(const QTreeWidgetItem *item) {
    return item ? item->data(0, Qt::UserRole).toInt() : 0;
}

QToolButton *addRowButton(QHBoxLayout &actions, const Icons::Resource &icon, const QString &label) {
    auto *button = new QToolButton(actions.parentWidget());
    button->setIcon(Icons::get(icon));
    button->setIconSize(Theme::iconSize("iconSmall"));
    button->setFixedSize(24, 24);
    button->setAutoRaise(true);
    button->setAccessibleName(label);
    button->setToolTip(label);
    actions.addWidget(button);
    return button;
}

int chooseProduct(QWidget *parent, const std::vector<ProductSummary> &products, const std::vector<int> &assigned) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Produkt hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *searchRow = new QHBoxLayout;
    layout->addLayout(searchRow);
    auto *search = addSearchField(*searchRow, "Produkte suchen");
    auto *productRow = new QHBoxLayout;
    layout->addLayout(productRow);
    auto *selection = addFilterComboBox(*productRow, "Produkt");
    selection->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selection->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    productRow->setStretch(0, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText("Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(selection, &QComboBox::currentIndexChanged, &dialog, [selection, accept] {
        accept->setEnabled(selection->currentIndex() >= 0);
    });

    const auto filter = [&, selection, search, accept] {
        const QSignalBlocker blocker(selection);
        const int selectedId = selection->currentData().toInt();
        const auto query = search->text().trimmed();
        selection->clear();
        for (const auto &entry : products) {
            const auto &product = entry.product;
            if (std::ranges::find(assigned, product.id) == assigned.end() && matchesProduct(product, query)) {
                const auto label = product.brand.isEmpty()
                    ? product.name : QString("%1 · %2").arg(product.name, product.brand);
                selection->addItem(label, product.id);
            }
        }
        selection->setPlaceholderText(selection->count() ? "Produkt auswählen" : "Keine Produkte verfügbar");
        selection->setCurrentIndex(selection->findData(selectedId));
        selection->setEnabled(selection->count() != 0);
        accept->setEnabled(selection->currentIndex() >= 0);
    };
    QObject::connect(search, &QLineEdit::textChanged, &dialog, filter);
    filter();
    prepareFormDialog(dialog, *buttons, 520);
    search->setFocus();
    return execDialog(dialog) == QDialog::Accepted ? selection->currentData().toInt() : 0;
}

bool confirmDelete(QWidget *parent, const QString &title, const QString &name) {
    return QMessageBox::question(parent, title, QString("„%1“ löschen?").arg(name),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}
}

ShoppingView::ShoppingView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, Theme::metric("spaceSm"), 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    auto *navigation = new QHBoxLayout;
    const int inset = Theme::metric("spaceMd");
    navigation->setContentsMargins(inset, 0, inset, 0);
    navigation->setSpacing(0);
    layout->addLayout(navigation);

    auto *pages = new QStackedWidget(this);
    auto *modes = new QButtonGroup(this);
    const std::array names{"Einkaufsliste", "Produkte", "Kaufentscheidungen"};
    const std::array icons{Icons::ShoppingList, Icons::BoxProduct, Icons::Favorite};
    for (int index = 0; index < static_cast<int>(names.size()); ++index) {
        auto *button = new QToolButton(this);
        button->setText(names[index]);
        button->setIcon(Icons::get(icons[index]));
        button->setIconSize(Theme::iconSize("iconStandard"));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setCheckable(true);
        button->setMinimumHeight(32);
        button->setProperty("joinedToNext", index + 1 < static_cast<int>(names.size()));
        button->setStyleSheet(Theme::style(Theme::calendarToolButton));
        modes->addButton(button, index);
        navigation->addWidget(button);

        auto *page = new QWidget(pages);
        auto *body = new QVBoxLayout(page);
        body->setContentsMargins(0, 0, 0, 0);
        body->setSpacing(Theme::metric("spaceXs"));
        pages->addWidget(page);
    }
    navigation->addStretch();
    modes->button(0)->setChecked(true);
    connect(modes, &QButtonGroup::idClicked, pages, &QStackedWidget::setCurrentIndex);
    layout->addWidget(pages, 1);

    auto &shopping = *static_cast<QVBoxLayout *>(pages->widget(0)->layout());
    shoppingStatus = messageLabel(shopping);
    shoppingEmpty = messageLabel(shopping, "Die Einkaufsliste ist leer.");
    shoppingRows = addRows(shopping, names[0]);

    auto &catalog = *static_cast<QVBoxLayout *>(pages->widget(1)->layout());
    catalog.parentWidget()->setStyleSheet(Theme::style(Theme::shoppingCatalog));
    auto *catalogSplitter = new WorkspaceSplitter(Qt::Horizontal, catalog.parentWidget());
    categoryTree = new QTreeWidget(catalogSplitter);
    categoryTree->setObjectName("productCategories");
    categoryTree->setAccessibleName("Produktkategorien");
    categoryTree->setColumnCount(2);
    categoryTree->setHeaderHidden(true);
    categoryTree->header()->setStretchLastSection(false);
    categoryTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    categoryTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    categoryTree->setMinimumWidth(140);
    categoryTree->setIndentation(16);
    categoryTree->setUniformRowHeights(true);
    categoryTree->setSelectionBehavior(QAbstractItemView::SelectRows);
    categoryTree->setContextMenuPolicy(Qt::CustomContextMenu);
    categoryTree->setMouseTracking(true);
    connect(categoryTree, &QTreeWidget::currentItemChanged, this, &ShoppingView::filterProducts);
    connect(categoryTree, &QTreeWidget::customContextMenuRequested, this, &ShoppingView::showCategoryMenu);

    auto *productPage = new QWidget(catalogSplitter);
    auto *productLayout = new QVBoxLayout(productPage);
    productLayout->setContentsMargins(0, 0, 0, 0);
    productLayout->setSpacing(Theme::metric("spaceXs"));
    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(inset, 0, inset, 0);
    productLayout->addLayout(searchRow);
    search = addSearchField(*searchRow, "Produkte suchen");
    productStatus = messageLabel(*productLayout);
    productEmpty = messageLabel(*productLayout);
    productRows = addRows(*productLayout, names[1]);
    connect(search, &QLineEdit::textChanged, this, &ShoppingView::filterProducts);
    catalogSplitter->setStretchFactor(1, 1);
    catalogSplitter->setSizes({200, 600});
    catalog.addWidget(catalogSplitter, 1);
    renderCategoryTree();

    auto &purchase = *static_cast<QVBoxLayout *>(pages->widget(2)->layout());
    decisionStatus = messageLabel(purchase);
    decisionEmpty = messageLabel(purchase, "Keine offenen Kaufentscheidungen.");
    decisionRows = addRows(purchase, names[2]);

    loadProducts();
    loadCategories();
    loadShoppingList();
    loadDecisions();
}

void ShoppingView::loadProducts() {
    const int request = ++productRequest;
    apiClient.getProducts(*this, [this, request](std::optional<std::vector<ProductSummary>> received) {
        if (request != productRequest) {
            return;
        }
        if (!received) {
            showMessage(*productStatus, "Die Produkte konnten nicht geladen werden.");
            showMessage(*decisionStatus, productStatus->text());
            return;
        }
        products = std::move(*received);
        productsReady = true;
        updateCategoryCounts();
        renderProducts();
        renderShoppingList();
        renderDecisions();
    });
}

void ShoppingView::loadCategories(const int expandedParent) {
    const int request = ++categoryRequest;
    apiClient.getProductCategories(*this, [this, request, expandedParent](
                                         std::optional<std::vector<ProductCategory>> received) {
        if (request != categoryRequest) {
            return;
        }
        if (!received) {
            showMessage(*productStatus, "Die Produktkategorien konnten nicht geladen werden.");
            return;
        }
        categories = std::move(*received);
        categoryPaths = productCategoryPaths(categories);
        renderCategoryTree(expandedParent);
        renderProducts();
    });
}

void ShoppingView::renderCategoryTree(const int expandedParent) {
    const QSignalBlocker blocker(categoryTree);
    const int selected = treeCategoryId(categoryTree->currentItem());
    QSet<int> expanded;
    if (expandedParent) {
        expanded.insert(expandedParent);
    }
    for (QTreeWidgetItemIterator item(categoryTree); *item; ++item) {
        if ((*item)->isExpanded()) {
            expanded.insert(treeCategoryId(*item));
        }
    }

    categoryTree->clear();
    auto *all = new QTreeWidgetItem(categoryTree, {"Alle Produkte"});
    QHash<int, QTreeWidgetItem *> items;
    auto countFont = categoryTree->font();
    countFont.setPixelSize(Theme::metric("fontCaption"));
    for (const auto &category : categories) {
        auto *item = new QTreeWidgetItem({category.name});
        item->setData(0, Qt::UserRole, category.id);
        item->setToolTip(0, categoryPaths.value(category.id).toHtmlEscaped());
        item->setForeground(1, Theme::color("textSecondary"));
        item->setFont(1, countFont);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        items.insert(category.id, item);
    }
    for (const auto &category : categories) {
        auto *item = items.value(category.id);
        if (auto *parent = items.value(category.parentId)) {
            parent->addChild(item);
        } else {
            categoryTree->addTopLevelItem(item);
        }
    }
    for (const int id : expanded) {
        if (auto *item = items.value(id)) {
            item->setExpanded(true);
        }
    }
    categoryTree->setCurrentItem(items.value(selected, all));
    updateCategoryCounts();
}

void ShoppingView::updateCategoryCounts() {
    QHash<int, int> counts;
    for (const auto &entry : products) {
        if (entry.product.categoryId) {
            ++counts[entry.product.categoryId];
        }
    }
    for (QTreeWidgetItemIterator item(categoryTree); *item; ++item) {
        const int count = counts.value(treeCategoryId(*item));
        (*item)->setText(1, count ? QString::number(count) : QString());
    }
}

void ShoppingView::loadShoppingList() {
    const int request = ++shoppingRequest;
    apiClient.getShoppingList(*this, [this, request](std::optional<std::vector<ShoppingListItem>> received) {
        if (request != shoppingRequest) {
            return;
        }
        if (!received) {
            showMessage(*shoppingStatus, "Die Einkaufsliste konnte nicht geladen werden.");
            return;
        }
        shoppingItems = std::move(*received);
        renderShoppingList();
        shoppingEmpty->setVisible(shoppingItems.empty());
    });
}

void ShoppingView::loadDecisions() {
    loadingDecisions = true;
    const int request = ++decisionRequest;
    apiClient.getPurchaseDecisions(*this, [this, request](std::optional<std::vector<PurchaseDecision>> received) {
        if (request != decisionRequest) {
            return;
        }
        loadingDecisions = false;
        if (!received) {
            showMessage(*decisionStatus, "Die Kaufentscheidungen konnten nicht geladen werden.");
            return;
        }
        std::erase_if(*received, [](const auto &decision) { return decision.status != PurchaseDecisionStatus::Open; });
        decisions = std::move(*received);
        renderDecisions();
        decisionEmpty->setVisible(decisions.empty());
    });
}

QWidget *ShoppingView::createProductImage(const Product &product, QWidget *parent, const bool catalog) {
    auto *image = new MediaImage(parent, Qt::KeepAspectRatio);
    image->setFixedSize(productImageWidth, productImageHeight);
    if (catalog) {
        image->setTransparentBackground();
        image->setEnabled(false);
    }
    if (!product.hasImage) {
        return image;
    }
    image->setAccessibleName("Produktbild vergrößern");
    image->enableExpandHover();
    const auto cacheKey = productThumbnailKey(product.id);
    QPixmap thumbnail;
    if (QPixmapCache::find(cacheKey, &thumbnail)) {
        image->setPixmap(thumbnail);
        image->setEnabled(true);
    } else {
        if (!catalog) {
            image->hide();
        }
        apiClient.getProductThumbnail(product.id, *image, [this, image, cacheKey, request = productRequest](const QPixmap &received) {
            if (!received.isNull()) {
                if (request == productRequest) {
                    QPixmapCache::insert(cacheKey, received);
                }
                image->setPixmap(received);
                image->setEnabled(true);
                image->show();
            }
        });
    }
    connect(image, &MediaImage::clicked, this, [this, id = product.id] { showProductImage(this, apiClient, id); });
    return image;
}

void ShoppingView::appendCatalogProductRow(const ProductSummary &entry) {
    const auto &product = entry.product;
    auto *row = new ListRow(*productRows);
    row->setObjectName("catalogProductRow");
    row->setAttribute(Qt::WA_StyledBackground);
    row->setCatalogMinimumHeight();
    row->body().addWidget(createProductImage(product, row, true));

    auto *details = new QVBoxLayout;
    details->setSpacing(0);
    details->setAlignment(Qt::AlignVCenter);
    const auto path = categoryPaths.value(product.categoryId);
    auto *breadcrumb = new ElidedLabel(path, row);
    breadcrumb->setObjectName("productBreadcrumb");
    breadcrumb->setFixedHeight(24);
    breadcrumb->setToolTip(path.toHtmlEscaped());
    details->addWidget(breadcrumb);

    auto *name = new ElidedLabel(product.name, row);
    name->setObjectName("productName");
    name->setToolTip(product.name.toHtmlEscaped());
    name->setFixedHeight(24);
    details->addWidget(name);
    auto *brand = new ElidedLabel(product.brand, row);
    brand->setObjectName("productBrand");
    brand->setToolTip(product.brand.toHtmlEscaped());
    brand->setFixedHeight(18);
    details->addWidget(brand);
    row->body().addLayout(details, 1);
    appendCatalogSources(*row, entry.sources);
    attachProductMenu(*row, product);
}

void ShoppingView::appendDecisionProductRow(const ProductSummary &entry, const int decisionId) {
    const auto &product = entry.product;
    auto *row = new ListRow(*decisionRows, true);
    if (product.hasImage) {
        row->body().addWidget(createProductImage(product, row));
    }
    auto *labels = new QVBoxLayout;
    labels->setSpacing(0);
    labels->addWidget(rowLabel(row, product.name, "font-size: ${fontBody}px;"));
    QStringList details;
    if (!product.brand.isEmpty()) {
        details << product.brand;
    }
    if (!entry.lowestPrice.isEmpty()) {
        details << euroPrice(entry.lowestPrice);
    }
    if (!details.isEmpty()) {
        labels->addWidget(rowLabel(row, details.join(" · "), "font-size: ${fontCaption}px; color: ${textSecondary};"));
    }
    row->body().addLayout(labels, 1);
    attachProductMenu(*row, product, decisionId);
}

void ShoppingView::attachProductMenu(QWidget &row, const Product &product, const int decisionId) {
    row.setFocusPolicy(Qt::StrongFocus);
    row.setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&row, &QWidget::customContextMenuRequested, this,
            [this, &row, product, decisionId](const QPoint &position) {
                showProductMenu(product, decisionId, row.mapToGlobal(position));
            });
}

void ShoppingView::renderProducts() {
    clearRows(*productRows);
    for (const auto &product : products) {
        appendCatalogProductRow(product);
    }
    filterProducts();
}

void ShoppingView::filterProducts() {
    const auto query = search->text().trimmed();
    const int categoryId = treeCategoryId(categoryTree->currentItem());
    bool hasMatch = false;
    for (int index = 0; index < productRows->count(); ++index) {
        auto *row = static_cast<ListRow *>(productRows->itemAt(index)->widget());
        const auto &product = products[index].product;
        const bool matches = (!categoryId || product.categoryId == categoryId) && matchesProduct(product, query);
        row->setVisible(matches);
        row->setSeparated(hasMatch);
        hasMatch |= matches;
    }
    if (!query.isEmpty()) {
        productEmpty->setText("Keine passenden Produkte gefunden.");
    } else {
        productEmpty->setText(categoryId ? "Keine Produkte in dieser Kategorie." : "Noch keine Produkte vorhanden.");
    }
    productEmpty->setVisible(productsReady && !hasMatch);
}

void ShoppingView::renderShoppingList() {
    clearRows(*shoppingRows);
    for (const auto &item : shoppingItems) {
        auto *row = new ListRow(*shoppingRows);
        const auto entry = std::ranges::find_if(products, [&item](const auto &candidate) {
            return candidate.product.id == item.productId;
        });
        if (entry != products.end() && entry->product.hasImage) {
            row->body().addWidget(createProductImage(entry->product, row));
        }
        auto *name = rowLabel(row, item.name.simplified(), "font-size: ${fontTitle}px;");
        name->setWordWrap(false);
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        name->setToolTip(item.name.toHtmlEscaped());
        row->body().addWidget(name, 1);

        auto *actions = new QWidget(row);
        auto *buttons = new QHBoxLayout(actions);
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->setSpacing(Theme::metric("spaceXs"));
        auto *purchase = addRowButton(*buttons, Icons::Check, "Als gekauft markieren");
        auto *remove = addRowButton(*buttons, Icons::Delete, "Aus der Einkaufsliste entfernen");
        actions->setEnabled(std::ranges::find(finishingItems, item.id) == finishingItems.end());
        row->setHoverActions(actions);
        connect(purchase, &QToolButton::clicked, this, [this, actions, id = item.id] {
            actions->setEnabled(false);
            finishShoppingItem(id, ShoppingListStatus::Purchased);
        });
        connect(remove, &QToolButton::clicked, this, [this, actions, id = item.id] {
            actions->setEnabled(false);
            finishShoppingItem(id, ShoppingListStatus::Removed);
        });
    }
}

void ShoppingView::renderDecisions() {
    clearRows(*decisionRows);
    for (const auto &decision : decisions) {
        auto *row = new ListRow(*decisionRows);
        auto *labels = new QVBoxLayout;
        labels->setSpacing(0);
        labels->addWidget(rowLabel(row, decision.name, "font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};"));
        if (!decision.description.isEmpty()) {
            labels->addWidget(rowLabel(row, decision.description, "color: ${textSecondary};"));
        }
        row->body().addLayout(labels, 1);
        row->setFocusPolicy(Qt::StrongFocus);
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this, [this, row, decision](const QPoint &position) {
            showDecisionMenu(decision, row->mapToGlobal(position));
        });

        for (const auto &entry : products) {
            if (std::ranges::find(decision.productIds, entry.product.id) != decision.productIds.end()) {
                appendDecisionProductRow(entry, decision.id);
            }
        }
    }
}

void ShoppingView::showProductMenu(const Product &product, const int decisionId, const QPoint &position) {
    QMenu menu(this);
    auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, id = product.id] {
        openProductEditor(id);
    });
    edit->setEnabled(!openingEditor);
    auto *editSources = menu.addAction(Icons::get(Icons::Link), "Bezugsquellen bearbeiten", this,
                                       [this, id = product.id] { openProductSourcesEditor(id); });
    editSources->setEnabled(!openingEditor);
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, product] { deleteProduct(product); });
    auto *add = menu.addAction(Icons::get(Icons::ShoppingList), "Zur Einkaufsliste hinzufügen", this,
                               [this, id = product.id, decisionId] {
        addProductToShoppingList(id, decisionId ? *decisionStatus : *productStatus);
    });
    add->setEnabled(!addingToShopping);

    menu.addSeparator();
    const bool imageReady = !changingProductImages.contains(product.id);
    auto *chooseImage = menu.addAction(Icons::get(Icons::Images), product.hasImage ? "Bild ändern" : "Bild hinzufügen",
                                       this, [this, id = product.id] { changeProductImage(id, false); });
    chooseImage->setEnabled(imageReady);
    if (product.hasImage) {
        auto *deleteImage = menu.addAction(Icons::get(Icons::Delete), "Bild löschen", this,
                                           [this, id = product.id] { changeProductImage(id, true); });
        deleteImage->setEnabled(imageReady);
    }

    if (decisionId) {
        menu.addSeparator();
        auto *remove = menu.addAction(Icons::get(Icons::Delete), "Aus Kaufentscheidung entfernen", this,
                                      [this, decisionId, productId = product.id] {
            changeDecisionProduct(decisionId, productId, false);
        });
        remove->setEnabled(!loadingDecisions && !changingDecision);
    }
    menu.exec(position);
}

void ShoppingView::changeProductImage(const int productId, const bool remove) {
    QString path;
    if (!remove) {
        path = showMediaFileDialog(this, "Produktbild auswählen", MediaFileType::Image);
        if (path.isEmpty()) return;
    }
    changingProductImages.insert(productId);
    apiClient.setProductImage(productId, path, *this, [this, productId, remove](const bool success) {
        changingProductImages.remove(productId);
        if (success) {
            QPixmapCache::remove(productThumbnailKey(productId));
            loadProducts();
        } else {
            QMessageBox::warning(this, "Produktbild", remove ? "Das Produktbild konnte nicht gelöscht werden."
                : "Das Produktbild konnte nicht gespeichert werden.");
        }
    });
}

void ShoppingView::showDecisionMenu(const PurchaseDecision &decision, const QPoint &position) {
    if (loadingDecisions || changingDecision) {
        return;
    }
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, decision] { editDecision(decision); });
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, decision] { deleteDecision(decision); });
    auto *finish = menu.addMenu(Icons::get(Icons::Check), "Abschließen");
    finish->addAction("Als entschieden abschließen", this, [this, id = decision.id] {
        finishDecision(id, PurchaseDecisionStatus::Decided);
    });
    finish->addAction("Verwerfen", this, [this, id = decision.id] {
        finishDecision(id, PurchaseDecisionStatus::Discarded);
    });
    auto *add = menu.addAction(Icons::get(Icons::Add), "Produkt hinzufügen", this,
                               [this, decision] { addDecisionProduct(decision); });
    add->setEnabled(productsReady);
    menu.exec(position);
}

void ShoppingView::createProduct() {
    openProductEditor(0);
}

void ShoppingView::openProductEditor(const int id) {
    if (openingEditor) {
        return;
    }
    openingEditor = true;
    if (!id) {
        showEditorWithCategories({});
        return;
    }
    apiClient.getProduct(id, *this, [this](std::optional<ProductDetails> details) {
        if (!details) {
            openingEditor = false;
            QMessageBox::warning(this, "Produkt bearbeiten", "Das Produkt konnte nicht geladen werden.");
            return;
        }
        showEditorWithCategories(std::move(details->product));
    });
}

void ShoppingView::openProductSourcesEditor(const int id) {
    if (openingEditor) {
        return;
    }
    openingEditor = true;
    apiClient.getProduct(id, *this, [this, id](std::optional<ProductDetails> details) {
        if (!details) {
            openingEditor = false;
            QMessageBox::warning(this, "Bezugsquellen bearbeiten", "Die Bezugsquellen konnten nicht geladen werden.");
            return;
        }
        const bool changed = showProductSourcesDialog(this, apiClient, id, std::move(details->sources));
        openingEditor = false;
        if (changed) {
            productStatus->hide();
            decisionStatus->hide();
            loadProducts();
        }
    });
}

void ShoppingView::showEditorWithCategories(Product product) {
    apiClient.getProductCategories(*this, [this, product = std::move(product)](
                                         std::optional<std::vector<ProductCategory>> received) mutable {
        if (!received) {
            openingEditor = false;
            QMessageBox::warning(this, "Produkt", "Die Produktkategorien konnten nicht geladen werden.");
            return;
        }
        const bool changed = showProductEditDialog(this, apiClient, std::move(product), *received);
        openingEditor = false;
        if (changed) {
            productStatus->hide();
            decisionStatus->hide();
            loadProducts();
            loadShoppingList();
        }
    });
}

void ShoppingView::createCategory() {
    editCategory(0, 0, {});
}

void ShoppingView::showCategoryMenu(const QPoint &position) {
    const auto *item = categoryTree->itemAt(position);
    const int id = treeCategoryId(item);
    if (!id) {
        return;
    }

    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Unterkategorie erstellen", this, [this, id] {
        editCategory(0, id, {});
    });
    menu.addAction(Icons::get(Icons::Edit), "Name bearbeiten", this, [this, id, name = item->text(0)] {
        editCategory(id, 0, name);
    });
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, id, name = item->text(0)] {
        deleteCategory(id, name);
    });
    menu.exec(categoryTree->viewport()->mapToGlobal(position));
}

void ShoppingView::editCategory(const int id, const int parentId, const QString &currentName) {
    const QString title = id ? "Kategorienamen bearbeiten" : parentId ? "Unterkategorie erstellen" : "Kategorie erstellen";
    const auto name = showTextInputDialog(this, title, "Name", id ? "Speichern" : "Erstellen", currentName);
    if (!name || name->trimmed().isEmpty()) {
        return;
    }

    apiClient.saveProductCategory(id, parentId, name->trimmed(), *this, [this, title, parentId](const bool success) {
        if (success) {
            productStatus->hide();
            loadCategories(parentId);
        } else {
            QMessageBox::warning(this, title, "Die Kategorie konnte nicht gespeichert werden.");
        }
    });
}

void ShoppingView::deleteCategory(const int id, const QString &name) {
    if (!confirmDelete(this, "Kategorie löschen", name)) {
        return;
    }

    apiClient.deleteProductCategory(id, *this, [this](const int status) {
        if (status == 204) {
            productStatus->hide();
            loadCategories();
        } else {
            QMessageBox::warning(this, "Kategorie löschen", status == 409
                ? "Der Kategorie sind direkt Produkte oder Unterkategorien zugeordnet."
                : "Die Kategorie konnte nicht gelöscht werden.");
        }
    });
}

void ShoppingView::deleteProduct(const Product &product) {
    if (!confirmDelete(this, "Produkt löschen", product.name)) {
        return;
    }
    apiClient.deleteProduct(product.id, *this, [this](const int status) {
        if (status == 204) {
            productStatus->hide();
            decisionStatus->hide();
            loadProducts();
            loadDecisions();
        } else {
            QMessageBox::warning(this, "Produkt löschen", status == 409
                ? "Das Produkt ist mit einem Einkaufslisteneintrag verknüpft und kann deshalb nicht gelöscht werden."
                : "Das Produkt konnte nicht gelöscht werden.");
        }
    });
}

void ShoppingView::addProductToShoppingList(const int id, QLabel &statusLabel) {
    if (addingToShopping) {
        return;
    }
    addingToShopping = true;
    statusLabel.hide();
    apiClient.addShoppingListItem(id, *this, [this, &statusLabel](const int status) {
        addingToShopping = false;
        showMessage(statusLabel, status == 201 ? "Zur Einkaufsliste hinzugefügt."
                                               : "Das Produkt konnte nicht zur Einkaufsliste hinzugefügt werden.");
        if (status == 201) {
            shoppingStatus->hide();
            loadShoppingList();
        }
    });
}

void ShoppingView::finishShoppingItem(const int id, const ShoppingListStatus status) {
    finishingItems.push_back(id);
    shoppingStatus->hide();
    apiClient.finishShoppingListItem(id, status, *this, [this, id](const int code) {
        std::erase(finishingItems, id);
        if (code == 204) {
            std::erase_if(shoppingItems, [id](const auto &item) { return item.id == id; });
            shoppingEmpty->setVisible(shoppingItems.empty());
        } else {
            showMessage(*shoppingStatus, "Der Status konnte nicht geändert werden.");
        }
        renderShoppingList();
        loadShoppingList();
    });
}

void ShoppingView::createDecision() {
    editDecision({});
}

void ShoppingView::editDecision(PurchaseDecision decision) {
    if (changingDecision || (decision.id && loadingDecisions)) {
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(decision.id ? "Kaufentscheidung bearbeiten" : "Kaufentscheidung erstellen");
    auto *form = new QFormLayout(&dialog);
    auto *name = new QLineEdit(decision.name, &dialog);
    auto *description = new QPlainTextEdit(decision.description, &dialog);
    form->addRow("Name", name);
    form->addRow("Beschreibung", description);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    save->setEnabled(!name->text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(name, &QLineEdit::textChanged, &dialog, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    name->setFocus();
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }
    decision.name = name->text().trimmed();
    decision.description = description->toPlainText().trimmed();
    changingDecision = true;
    decisionStatus->hide();
    apiClient.savePurchaseDecision(decision, *this, [this](const int id) {
        finishDecisionChange(id != 0, "Die Kaufentscheidung konnte nicht gespeichert werden.");
    });
}

void ShoppingView::deleteDecision(const PurchaseDecision &decision) {
    if (!confirmDelete(this, "Kaufentscheidung löschen", decision.name)) {
        return;
    }
    changingDecision = true;
    decisionStatus->hide();
    apiClient.deletePurchaseDecision(decision.id, *this, [this](const bool success) {
        finishDecisionChange(success, "Die Kaufentscheidung konnte nicht gelöscht werden.");
    });
}

void ShoppingView::finishDecision(const int id, const PurchaseDecisionStatus status) {
    changingDecision = true;
    decisionStatus->hide();
    apiClient.finishPurchaseDecision(id, status, *this, [this](const bool success) {
        finishDecisionChange(success, "Die Kaufentscheidung konnte nicht abgeschlossen werden.");
    });
}

void ShoppingView::addDecisionProduct(const PurchaseDecision &decision) {
    if (const int productId = chooseProduct(this, products, decision.productIds)) {
        changeDecisionProduct(decision.id, productId, true);
    }
}

void ShoppingView::changeDecisionProduct(const int decisionId, const int productId, const bool add) {
    changingDecision = true;
    decisionStatus->hide();
    apiClient.changePurchaseDecisionProduct(decisionId, productId, add, *this, [this, add](const bool success) {
        finishDecisionChange(success, add ? "Das Produkt konnte nicht zugeordnet werden."
                                          : "Die Produktzuordnung konnte nicht entfernt werden.");
    });
}

void ShoppingView::finishDecisionChange(const bool success, const QString &error) {
    changingDecision = false;
    if (success) {
        loadDecisions();
    } else {
        QMessageBox::warning(this, "Kaufentscheidung", error);
    }
}
