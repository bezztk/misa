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
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace {
constexpr QSize catalogImageSize{38, 32};
constexpr QSize shoppingImageSize{32, 28};
constexpr QSize decisionImageSize{180, 126};

QString productThumbnailKey(const int imageId) {
    return QString("product-thumbnail:%1").arg(imageId);
}

class ListRow final : public QWidget {
public:
    explicit ListRow(QVBoxLayout &list) : QWidget(list.parentWidget()) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *separator = new QWidget(this);
        separator->setFixedHeight(Theme::metric("borderWidth"));
        separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
        separator->setVisible(list.count() != 0);
        layout->addWidget(separator);

        content = new QHBoxLayout;
        const int inset = Theme::metric("spaceMd");
        const int padding = Theme::metric("spaceXs");
        content->setContentsMargins(inset, padding, inset, padding);
        content->setSpacing(Theme::metric("spaceSm"));
        layout->addLayout(content);
        list.addWidget(this);
    }

    QHBoxLayout &body() const { return *content; }

    void addSection(QWidget *section) { layout()->addWidget(section); }

    void setHoverActions(QWidget *actions) {
        hoverActions = actions;
        actions->setVisible(underMouse() || hasFocus());
        auto policy = actions->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        actions->setSizePolicy(policy);
        content->addWidget(actions);
    }

protected:
    bool event(QEvent *event) override {
        if (hoverActions && (event->type() == QEvent::Enter || event->type() == QEvent::Leave
            || event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
            hoverActions->setVisible(underMouse() || hasFocus());
        }
        return QWidget::event(event);
    }

private:
    QHBoxLayout *content;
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

void clearRows(QVBoxLayout &list, const int first = 0) {
    while (auto *item = list.takeAt(first)) {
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

ElidedLabel *singleLine(QWidget *parent, const QString &text, const char *role = "") {
    auto *label = new ElidedLabel(text, parent);
    label->setObjectName(role);
    label->setToolTip(text.toHtmlEscaped());
    return label;
}

void addCatalogColumns(QHBoxLayout &layout, QWidget *arrow, QWidget *image,
                       const std::array<QString, 5> &values, const bool header = false) {
    arrow->setFixedWidth(22);
    layout.addWidget(arrow);
    image->setFixedWidth(catalogImageSize.width());
    layout.addWidget(image);

    auto *parent = layout.parentWidget();
    const std::array roles{"productName", "productMetadata", "productMetadata", "productMetadata", "productPrice"};
    const std::array weights{3, 2, 3};
    for (int column = 0; column < static_cast<int>(values.size()); ++column) {
        auto *label = singleLine(parent, values[column], header ? "catalogHeading" : roles[column]);
        if (column < static_cast<int>(weights.size())) {
            layout.addWidget(label, weights[column]);
        } else {
            label->setFixedWidth(column == 3 ? 62 : 94);
            label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            layout.addWidget(label);
        }
    }
}

QWidget *createCatalogSources(QWidget *parent, const std::vector<ProductSource> &sources) {
    auto *section = new QWidget(parent);
    auto *list = new QVBoxLayout(section);
    list->setContentsMargins(
        Theme::metric("spaceMd") + 22 + catalogImageSize.width() + 2 * Theme::metric("spaceSm"),
        0, Theme::metric("spaceMd"), Theme::metric("spaceXs"));
    list->setSpacing(Theme::metric("spaceTight"));
    const int iconSize = Theme::iconSize("iconSmall").width();
    for (const auto &source : sources) {
        auto *line = new QHBoxLayout;
        line->setSpacing(Theme::metric("spaceSm"));
        list->addLayout(line);
        const auto name = source.name.isEmpty() ? source.url : source.name;
        auto *label = new QLabel(section);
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
        auto *price = singleLine(section, source.price.isEmpty() ? "—" : euroPrice(source.price), "productPrice");
        price->setFixedWidth(94);
        price->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        line->addWidget(price, 0, Qt::AlignTop);
    }
    return section;
}

QString decisionStatusText(const PurchaseDecisionStatus status) {
    switch (status) {
        case PurchaseDecisionStatus::Open: return "Offen";
        case PurchaseDecisionStatus::Decided: return "Entschieden";
        case PurchaseDecisionStatus::Discarded: return "Verworfen";
    }
    return {};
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

int chooseProduct(QWidget *parent, const std::vector<ProductSummary> &products,
                  const std::vector<PurchaseDecisionCandidate> &assigned) {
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
            if (std::ranges::find(assigned, product.id, &PurchaseDecisionCandidate::productId) == assigned.end()
                && matchesProduct(product, query)) {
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
    setStyleSheet(Theme::style(Theme::shoppingCatalog));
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
    shoppingTotal = messageLabel(shopping);
    shoppingTotal->setObjectName("shoppingTotal");
    shoppingTotal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto &catalog = *static_cast<QVBoxLayout *>(pages->widget(1)->layout());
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
    auto *header = new ListRow(*productRows);
    header->setAccessibleName("Produktspalten");
    addCatalogColumns(header->body(), new QWidget(header), new QWidget(header),
                      {"Produkt", "Marke", "Kategorie", "Anbieter", "Bestpreis"}, true);
    header->hide();
    productHeader = header;
    connect(search, &QLineEdit::textChanged, this, &ShoppingView::filterProducts);
    catalogSplitter->setStretchFactor(1, 1);
    catalogSplitter->setSizes({200, 600});
    catalog.addWidget(catalogSplitter, 1);
    renderCategoryTree();

    auto &purchase = *static_cast<QVBoxLayout *>(pages->widget(2)->layout());
    decisionStatus = messageLabel(purchase);
    auto *decisionSplitter = new WorkspaceSplitter(Qt::Horizontal, purchase.parentWidget());
    decisionNav = new QTreeWidget(decisionSplitter);
    decisionNav->setObjectName("decisionNavigation");
    decisionNav->setAccessibleName("Kaufentscheidungen");
    decisionNav->setColumnCount(2);
    decisionNav->setHeaderLabels({"Kaufentscheidung", "Kandidaten"});
    decisionNav->setHeaderHidden(true);
    decisionNav->header()->setStretchLastSection(false);
    decisionNav->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    decisionNav->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    decisionNav->setRootIsDecorated(false);
    decisionNav->setUniformRowHeights(true);
    decisionNav->setMinimumWidth(140);
    decisionNav->setMouseTracking(true);
    decisionNav->setSelectionBehavior(QAbstractItemView::SelectRows);
    decisionNav->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(decisionNav, &QTreeWidget::currentItemChanged, this, &ShoppingView::renderDecisionDetail);
    connect(decisionNav, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        const int id = treeCategoryId(decisionNav->itemAt(position));
        if (const auto it = std::ranges::find(decisions, id, &PurchaseDecision::id); it != decisions.end()) {
            const auto decision = *it;
            showDecisionMenu(decision, decisionNav->viewport()->mapToGlobal(position));
        }
    });

    auto *decisionPage = new QWidget(decisionSplitter);
    auto *detailLayout = new QVBoxLayout(decisionPage);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(0);
    decisionEmpty = messageLabel(*detailLayout, "Keine Kaufentscheidungen vorhanden.");
    decisionRows = addRows(*detailLayout, names[2]);
    decisionSplitter->setStretchFactor(1, 1);
    decisionSplitter->setSizes({220, 580});
    purchase.addWidget(decisionSplitter, 1);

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
        renderDecisionDetail();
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
        renderShoppingList();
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

void ShoppingView::loadDecisions(const int selectedId) {
    loadingDecisions = true;
    const int request = ++decisionRequest;
    apiClient.getPurchaseDecisions(*this, [this, request, selectedId](std::optional<std::vector<PurchaseDecision>> received) {
        if (request != decisionRequest) {
            return;
        }
        loadingDecisions = false;
        if (!received) {
            showMessage(*decisionStatus, "Die Kaufentscheidungen konnten nicht geladen werden.");
            return;
        }
        decisions = std::move(*received);
        renderDecisions(selectedId);
    });
}

QWidget *ShoppingView::createProductImage(const int imageId, QWidget *parent, const QSize &size) {
    auto *image = new MediaImage(parent, Qt::KeepAspectRatio);
    image->setFixedSize(size);
    image->setTransparentBackground();
    image->setEnabled(false);
    if (!imageId) {
        return image;
    }
    image->setAccessibleName("Produktbild vergrößern");
    image->setCursor(Qt::PointingHandCursor);
    image->setToolTip("Produktbild vergrößern");
    const auto cacheKey = productThumbnailKey(imageId);
    QPixmap thumbnail;
    if (QPixmapCache::find(cacheKey, &thumbnail)) {
        image->setPixmap(thumbnail);
        image->setEnabled(true);
    } else {
        apiClient.getMediaThumbnail(imageId, *image, [this, image, cacheKey, request = productRequest](const QPixmap &received) {
            if (!received.isNull()) {
                if (request == productRequest) {
                    QPixmapCache::insert(cacheKey, received);
                }
                image->setPixmap(received);
                image->setEnabled(true);
            }
        });
    }
    connect(image, &MediaImage::clicked, this, [this, imageId] { showMediaAssetImage(this, apiClient, imageId); });
    return image;
}

void ShoppingView::appendCatalogProductRow(const ProductSummary &entry) {
    const auto &product = entry.product;
    auto *row = new ListRow(*productRows);
    row->setObjectName("catalogProductRow");
    row->setAttribute(Qt::WA_StyledBackground);
    QWidget *expander;
    if (entry.sources.empty()) {
        expander = new QWidget(row);
    } else {
        auto *toggle = new QToolButton(row);
        expander = toggle;
        toggle->setAutoRaise(true);
        toggle->setCheckable(true);
        toggle->setFixedHeight(24);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setAccessibleName("Bezugsquellen anzeigen");
        toggle->setToolTip("Bezugsquellen anzeigen");
        connect(toggle, &QToolButton::toggled, row, [row, toggle, &entry, sources = static_cast<QWidget *>(nullptr)](bool open) mutable {
            if (open && !sources) {
                sources = createCatalogSources(row, entry.sources);
                row->addSection(sources);
            }
            sources->setVisible(open);
            toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            const QString label = open ? "Bezugsquellen ausblenden" : "Bezugsquellen anzeigen";
            toggle->setAccessibleName(label);
            toggle->setToolTip(label);
        });
    }
    addCatalogColumns(row->body(), expander, createProductImage(product.imageId, row, catalogImageSize),
                      {product.name, product.brand, categoryPaths.value(product.categoryId),
                       QString::number(entry.sources.size()), entry.lowestPrice.isEmpty() ? "—" : euroPrice(entry.lowestPrice)});
    attachProductMenu(*row, product);
}

QWidget *ShoppingView::createDecisionCard(const ProductSummary &entry, const int decisionId,
                                          const QString &note, QWidget *parent) {
    const auto &product = entry.product;
    auto *card = new QWidget(parent);
    card->setObjectName("decisionCandidate");
    card->setAttribute(Qt::WA_StyledBackground);
    card->setFixedWidth(decisionImageSize.width());
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *cover = new QWidget(card);
    cover->setObjectName("decisionCover");
    cover->setAttribute(Qt::WA_StyledBackground);
    auto *coverLayout = new QVBoxLayout(cover);
    coverLayout->setContentsMargins(0, 0, 0, 0);
    coverLayout->addWidget(createProductImage(product.imageId, cover, decisionImageSize));
    layout->addWidget(cover);
    auto *labels = new QVBoxLayout;
    const int padding = Theme::metric("spaceSm");
    labels->setContentsMargins(padding, padding, padding, padding);
    labels->setSpacing(Theme::metric("spaceTight"));
    labels->addWidget(singleLine(card, product.name, "productName"));
    labels->addWidget(singleLine(card, entry.lowestPrice.isEmpty() ? "Kein Preis" : euroPrice(entry.lowestPrice),
                                "productPrice"));
    auto *preview = rowLabel(card, note, "font-size: ${fontCaption}px; color: ${textSecondary};");
    preview->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    preview->ensurePolished();
    preview->setFixedHeight(3 * preview->fontMetrics().lineSpacing());
    preview->setToolTip(note.toHtmlEscaped());
    labels->addWidget(preview);
    layout->addLayout(labels);
    attachProductMenu(*card, product, decisionId, note);
    return card;
}

void ShoppingView::attachProductMenu(QWidget &row, const Product &product, const int decisionId, const QString &note) {
    row.setFocusPolicy(Qt::StrongFocus);
    row.setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&row, &QWidget::customContextMenuRequested, this,
            [this, &row, product, decisionId, note](const QPoint &position) {
                showProductMenu(product, decisionId, note, row.mapToGlobal(position));
            });
}

void ShoppingView::renderProducts() {
    clearRows(*productRows, 1);
    for (const auto &product : products) {
        appendCatalogProductRow(product);
    }
    filterProducts();
}

void ShoppingView::filterProducts() {
    const auto query = search->text().trimmed();
    const int categoryId = treeCategoryId(categoryTree->currentItem());
    bool hasMatch = false;
    for (int index = 1; index < productRows->count(); ++index) {
        auto *row = static_cast<ListRow *>(productRows->itemAt(index)->widget());
        const auto &product = products[index - 1].product;
        const bool matches = (!categoryId || product.categoryId == categoryId) && matchesProduct(product, query);
        row->setVisible(matches);
        hasMatch |= matches;
    }
    productHeader->setVisible(hasMatch);
    if (!query.isEmpty()) {
        productEmpty->setText("Keine passenden Produkte gefunden.");
    } else {
        productEmpty->setText(categoryId ? "Keine Produkte in dieser Kategorie." : "Noch keine Produkte vorhanden.");
    }
    productEmpty->setVisible(productsReady && !hasMatch);
}

void ShoppingView::renderShoppingList() {
    clearRows(*shoppingRows);
    QHash<int, const ProductSummary *> byProduct;
    for (const auto &entry : products) {
        byProduct.insert(entry.product.id, &entry);
    }
    QHash<int, const ProductCategory *> byCategory;
    for (const auto &category : categories) {
        byCategory.insert(category.id, &category);
    }
    QHash<int, QList<const ShoppingListItem *>> groups;
    for (const auto &item : shoppingItems) {
        int groupId = 0;
        if (const auto *entry = byProduct.value(item.productId)) {
            for (auto *category = byCategory.value(entry->product.categoryId); category;
                 category = byCategory.value(category->parentId)) {
                groupId = category->id;
            }
        }
        groups[groupId].append(&item);
    }

    double total = 0;
    int missingPrices = 0;
    const auto appendItem = [&](const ShoppingListItem &item) {
        const auto *entry = byProduct.value(item.productId);
        const QString price = entry ? entry->lowestPrice : QString();
        if (price.isEmpty()) {
            ++missingPrices;
        } else {
            total += price.toDouble() * (item.quantityUnit == "piece" ? item.quantity : 1);
        }

        auto *row = new ListRow(*shoppingRows);
        row->setObjectName("shoppingItemRow");
        row->setAttribute(Qt::WA_StyledBackground);
        row->body().addWidget(createProductImage(entry ? entry->product.imageId : 0, row, shoppingImageSize));
        row->body().addWidget(singleLine(row, item.name, "productName"), 1);
        const auto unit = item.quantityUnit == "piece" ? QString("Stk.") : item.quantityUnit;
        auto *quantity = singleLine(row, item.quantity ? QString("%1 %2").arg(item.quantity).arg(unit) : QString(),
                                    "productMetadata");
        quantity->setFixedWidth(88);
        quantity->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->body().addWidget(quantity);
        auto *priceLabel = singleLine(row, price.isEmpty() ? "—" : euroPrice(price), "productPrice");
        priceLabel->setFixedWidth(94);
        priceLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->body().addWidget(priceLabel);

        row->setFocusPolicy(Qt::StrongFocus);
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this, [this, row, item](const QPoint &position) {
            QMenu menu(this);
            auto *edit = menu.addAction(Icons::get(Icons::Edit), item.quantity ? "Menge bearbeiten" : "Menge hinzufügen",
                                        this, [this, item] { editShoppingQuantity(item); });
            edit->setEnabled(!changingShoppingItems.contains(item.id));
            menu.exec(row->mapToGlobal(position));
        });

        auto *actions = new QWidget(row);
        auto *buttons = new QHBoxLayout(actions);
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->setSpacing(Theme::metric("spaceXs"));
        auto *purchase = addRowButton(*buttons, Icons::Check, "Als gekauft markieren");
        auto *remove = addRowButton(*buttons, Icons::Delete, "Aus der Einkaufsliste entfernen");
        actions->setEnabled(!changingShoppingItems.contains(item.id));
        row->setHoverActions(actions);
        connect(purchase, &QToolButton::clicked, this, [this, actions, id = item.id] {
            actions->setEnabled(false);
            finishShoppingItem(id, ShoppingListStatus::Purchased);
        });
        connect(remove, &QToolButton::clicked, this, [this, actions, id = item.id] {
            actions->setEnabled(false);
            finishShoppingItem(id, ShoppingListStatus::Removed);
        });
    };

    const auto appendGroup = [&](const int id, const QString &name) {
        const auto group = groups.constFind(id);
        if (group == groups.cend()) {
            return;
        }
        auto *heading = new ListRow(*shoppingRows);
        heading->body().addWidget(singleLine(heading, name, "shoppingGroup"), 1);
        for (const auto *item : group.value()) {
            appendItem(*item);
        }
    };
    for (const auto &category : categories) {
        if (!category.parentId) {
            appendGroup(category.id, category.name);
        }
    }
    appendGroup(0, "Ohne Kategorie");
    QString summary = shoppingItems.size() == static_cast<size_t>(missingPrices)
        ? QString("Gesamtsumme  —")
        : QString("Gesamtsumme  %1").arg(germanUiLocale().toCurrencyString(total, "€"));
    if (missingPrices) {
        summary += QString(" · %1 ohne Preis").arg(missingPrices);
    }
    shoppingTotal->setText(summary);
    shoppingTotal->setVisible(!shoppingItems.empty());
}

void ShoppingView::renderDecisions(int selectedId) {
    {
        const QSignalBlocker blocker(decisionNav);
        if (!selectedId) {
            selectedId = treeCategoryId(decisionNav->currentItem());
        }
        QTreeWidgetItem *selected = nullptr;
        decisionNav->clear();
        for (const auto &decision : decisions) {
            auto *item = new QTreeWidgetItem(decisionNav, {decision.name.simplified(), QString::number(decision.candidates.size())});
            item->setData(0, Qt::UserRole, decision.id);
            item->setToolTip(0, decision.name.toHtmlEscaped());
            item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            item->setForeground(1, Theme::color("textSecondary"));
            if (decision.id == selectedId) {
                selected = item;
            }
        }
        decisionNav->setCurrentItem(selected ? selected : decisionNav->topLevelItem(0));
    }
    renderDecisionDetail();
}

void ShoppingView::renderDecisionDetail() {
    clearRows(*decisionRows);
    const int id = treeCategoryId(decisionNav->currentItem());
    const auto selected = std::ranges::find(decisions, id, &PurchaseDecision::id);
    decisionEmpty->setVisible(!loadingDecisions && decisions.empty());
    if (selected == decisions.end()) {
        return;
    }
    const auto &decision = *selected;
    auto *detail = new ListRow(*decisionRows);
    auto *title = singleLine(detail, decision.name, "decisionTitle");
    detail->body().addWidget(title, 1);
    auto *actions = new QToolButton(detail);
    actions->setText("Aktionen");
    actions->setAutoRaise(true);
    detail->body().addWidget(actions);
    connect(actions, &QToolButton::clicked, this, [this, actions, decision] {
        showDecisionMenu(decision, actions->mapToGlobal(QPoint(0, actions->height())));
    });

    auto *info = new QWidget(detail);
    auto *fields = new QVBoxLayout(info);
    const int inset = Theme::metric("spaceMd");
    fields->setContentsMargins(inset, 0, inset, Theme::metric("spaceSm"));
    fields->setSpacing(Theme::metric("spaceXs"));
    if (!decision.description.isEmpty()) {
        fields->addWidget(rowLabel(info, decision.description, "color: ${textSecondary};"));
    }
    const auto budget = decision.budget.isEmpty() ? QString("—") : euroPrice(decision.budget);
    fields->addWidget(rowLabel(info, QString("Budget  %1    ·    Status  %2").arg(budget, decisionStatusText(decision.status)),
                               "font-size: ${fontCaption}px; color: ${textSecondary};"));
    detail->addSection(info);

    if (decision.candidates.empty()) {
        showMessage(*messageLabel(*decisionRows), "Keine Produktkandidaten hinterlegt.");
        return;
    }
    auto *scroll = new QScrollArea(decisionRows->parentWidget());
    scroll->setAccessibleName("Produktkandidaten");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *cardContainer = new QWidget(scroll);
    auto *cards = new QHBoxLayout(cardContainer);
    cards->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    cards->setContentsMargins(inset, Theme::metric("spaceSm"), inset, 0);
    cards->setSpacing(Theme::metric("spaceSm"));
    for (const auto &entry : products) {
        const auto candidate = std::ranges::find(decision.candidates, entry.product.id, &PurchaseDecisionCandidate::productId);
        if (candidate != decision.candidates.end()) {
            cards->addWidget(createDecisionCard(entry, id, candidate->note, cardContainer));
        }
    }
    scroll->setWidget(cardContainer);
    scroll->setFixedHeight(cards->sizeHint().height() + scroll->horizontalScrollBar()->sizeHint().height());
    decisionRows->addWidget(scroll);
}

void ShoppingView::showProductMenu(const Product &product, const int decisionId, const QString &note, const QPoint &position) {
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
                               [this, id = product.id] {
        addProductToShoppingList(id);
    });
    add->setEnabled(!addingToShopping);

    menu.addSeparator();
    const bool imageReady = !changingProductImages.contains(product.id);
    auto *chooseImage = menu.addAction(Icons::get(Icons::Images), product.imageId ? "Bild ändern" : "Bild hinzufügen",
                                       this, [this, id = product.id] { changeProductImage(id, false); });
    chooseImage->setEnabled(imageReady);
    if (product.imageId) {
        auto *deleteImage = menu.addAction(Icons::get(Icons::Delete), "Bild löschen", this,
                                           [this, id = product.id] { changeProductImage(id, true); });
        deleteImage->setEnabled(imageReady);
    }

    if (decisionId) {
        menu.addSeparator();
        auto *editNote = menu.addAction(Icons::get(Icons::Edit), note.isEmpty() ? "Notiz hinzufügen" : "Notiz bearbeiten",
                                        this, [this, decisionId, product, note] {
            editDecisionProductNote(decisionId, product, note);
        });
        editNote->setEnabled(!loadingDecisions && !changingDecision);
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
    if (decision.status == PurchaseDecisionStatus::Open) {
        auto *finish = menu.addMenu(Icons::get(Icons::Check), "Abschließen");
        finish->addAction("Als entschieden abschließen", this, [this, id = decision.id] {
            finishDecision(id, PurchaseDecisionStatus::Decided);
        });
        finish->addAction("Verwerfen", this, [this, id = decision.id] {
            finishDecision(id, PurchaseDecisionStatus::Discarded);
        });
    }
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

void ShoppingView::addProductToShoppingList(const int id) {
    if (addingToShopping) {
        return;
    }
    addingToShopping = true;
    apiClient.addShoppingListItem(id, *this, [this](const int status) {
        addingToShopping = false;
        if (status == 201) {
            emit toastRequested("Zur Einkaufsliste hinzugefügt.");
        } else if (status == 409) {
            emit toastRequested("Das Produkt steht bereits auf der Einkaufsliste.");
        } else {
            emit toastRequested("Das Produkt konnte nicht zur Einkaufsliste hinzugefügt werden.");
        }
        if (status == 201 || status == 409) {
            loadShoppingList();
        }
    });
}

void ShoppingView::editShoppingQuantity(const ShoppingListItem &item) {
    QDialog dialog(this);
    dialog.setWindowTitle("Menge · " + item.name);
    auto *form = new QFormLayout(&dialog);
    auto *unit = new QComboBox(&dialog);
    unit->addItem("Keine Menge", QString());
    unit->addItem("Stück", "piece");
    unit->addItem("Gramm", "g");
    unit->addItem("Milliliter", "ml");
    unit->setCurrentIndex(item.quantity ? unit->findData(item.quantityUnit) : 1);
    auto *quantity = new QSpinBox(&dialog);
    quantity->setRange(1, std::numeric_limits<int>::max());
    quantity->setValue(item.quantity ? item.quantity : 1);
    quantity->setEnabled(unit->currentIndex() > 0);
    connect(unit, &QComboBox::currentIndexChanged, quantity, [quantity](const int index) {
        quantity->setEnabled(index > 0);
    });
    form->addRow("Einheit", unit);
    form->addRow("Menge", quantity);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted || changingShoppingItems.contains(item.id)) {
        return;
    }

    const auto selectedUnit = unit->currentData().toString();
    const int selectedQuantity = selectedUnit.isEmpty() ? 0 : quantity->value();
    changingShoppingItems.insert(item.id);
    renderShoppingList();
    shoppingStatus->hide();
    apiClient.setShoppingListQuantity(item.id, selectedQuantity, selectedUnit,
        *this, [this, id = item.id, selectedQuantity, selectedUnit](const bool success) {
            changingShoppingItems.remove(id);
            if (success) {
                if (auto item = std::ranges::find(shoppingItems, id, &ShoppingListItem::id); item != shoppingItems.end()) {
                    item->quantity = selectedQuantity;
                    item->quantityUnit = selectedUnit;
                }
            } else {
                showMessage(*shoppingStatus, "Die Menge konnte nicht gespeichert werden.");
            }
            renderShoppingList();
            loadShoppingList();
        });
}

void ShoppingView::finishShoppingItem(const int id, const ShoppingListStatus status) {
    if (changingShoppingItems.contains(id)) {
        return;
    }
    changingShoppingItems.insert(id);
    shoppingStatus->hide();
    apiClient.finishShoppingListItem(id, status, *this, [this, id](const int code) {
        changingShoppingItems.remove(id);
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
    auto *budget = new QLineEdit(QString(decision.budget).replace('.', ','), &dialog);
    budget->setValidator(new QRegularExpressionValidator(QRegularExpression(R"((?:[0-9]{1,10}(?:[.,][0-9]{1,2})?)?)"),
                                                         budget));
    form->addRow("Name", name);
    form->addRow("Beschreibung", description);
    form->addRow("Budget (€)", budget);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [name, budget, save] {
        save->setEnabled(!name->text().trimmed().isEmpty() && budget->hasAcceptableInput());
    };
    connect(name, &QLineEdit::textChanged, &dialog, updateSave);
    connect(budget, &QLineEdit::textChanged, &dialog, updateSave);
    updateSave();
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    name->setFocus();
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }
    decision.name = name->text().trimmed();
    decision.description = description->toPlainText().trimmed();
    decision.budget = budget->text().replace(',', '.');
    changingDecision = true;
    decisionStatus->hide();
    apiClient.savePurchaseDecision(decision, *this, [this, creating = !decision.id](const int id) {
        finishDecisionChange(id != 0, "Die Kaufentscheidung konnte nicht gespeichert werden.", creating ? id : 0);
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
    if (const int productId = chooseProduct(this, products, decision.candidates)) {
        changeDecisionProduct(decision.id, productId, true);
    }
}

void ShoppingView::editDecisionProductNote(const int decisionId, const Product &product, const QString &note) {
    QDialog dialog(this);
    dialog.setWindowTitle("Notiz · " + product.name);
    auto *form = new QFormLayout(&dialog);
    auto *editor = new QPlainTextEdit(note, &dialog);
    form->addRow("Notiz", editor);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    editor->setFocus();
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }
    changingDecision = true;
    decisionStatus->hide();
    apiClient.setPurchaseDecisionProductNote(decisionId, product.id, editor->toPlainText().trimmed(),
        *this, [this](const bool success) {
            finishDecisionChange(success, "Die Notiz konnte nicht gespeichert werden.");
        });
}

void ShoppingView::changeDecisionProduct(const int decisionId, const int productId, const bool add) {
    changingDecision = true;
    decisionStatus->hide();
    apiClient.changePurchaseDecisionProduct(decisionId, productId, add, *this, [this, add](const bool success) {
        finishDecisionChange(success, add ? "Das Produkt konnte nicht zugeordnet werden."
                                          : "Die Produktzuordnung konnte nicht entfernt werden.");
    });
}

void ShoppingView::finishDecisionChange(const bool success, const QString &error, const int selectedId) {
    changingDecision = false;
    if (success) {
        loadDecisions(selectedId);
    } else {
        QMessageBox::warning(this, "Kaufentscheidung", error);
    }
}
