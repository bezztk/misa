#include "ShoppingView.h"

#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "ProductCategoryPaths.h"
#include "ProductEditDialog.h"
#include "ProductSourcesDialog.h"
#include "SoundFeedback.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHash>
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
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace {
constexpr QSize catalogImageSize{38, 32};
constexpr QSize shoppingImageSize{38, 34};
constexpr QSize decisionImageSize{216, 150};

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

private:
    QHBoxLayout *content;
};

QVBoxLayout *addRows(QVBoxLayout &page, const QString &name, const Qt::ScrollBarPolicy horizontalPolicy) {
    auto *scroll = new QScrollArea(page.parentWidget());
    scroll->setAccessibleName(name);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(horizontalPolicy);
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

QLabel *decisionLabel(QWidget *parent, const QString &text, const char *role) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(role);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

ElidedLabel *singleLine(QWidget *parent, const QString &text, const char *role = "") {
    auto *label = new ElidedLabel(text, parent);
    label->setObjectName(role);
    label->setToolTip(text.toHtmlEscaped());
    return label;
}

QLabel *offerLabel(QWidget *parent, const QString &text, const QString &url) {
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    auto policy = label->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    label->setSizePolicy(policy);
    if (url.isEmpty()) {
        label->setTextFormat(Qt::PlainText);
        label->setText(text);
    } else {
        label->setTextFormat(Qt::RichText);
        label->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
        label->setOpenExternalLinks(true);
        label->setToolTip(url.toHtmlEscaped());
        label->setText(QString("<a href=\"%1\">%2</a>").arg(url.toHtmlEscaped(), text.toHtmlEscaped()));
    }
    return label;
}

QWidget *createCatalogSources(QWidget *parent, const std::vector<ProductSource> &sources) {
    auto *section = new QWidget(parent);
    auto *list = new QVBoxLayout(section);
    list->setContentsMargins(
        Theme::metric("spaceMd") + catalogImageSize.width() + Theme::metric("spaceSm"),
        0, Theme::metric("spaceMd"), Theme::metric("spaceXs"));
    list->setSpacing(Theme::metric("spaceTight"));
    for (const auto &source : sources) {
        auto *line = new QHBoxLayout;
        line->setSpacing(Theme::metric("spaceSm"));
        list->addLayout(line);
        auto *label = offerLabel(section, source.name.isEmpty() ? source.url : source.name, source.url);
        line->addWidget(label, 1);
        auto *price = new QLabel(source.price.isEmpty() ? "—" : euroPrice(source.price), section);
        price->setObjectName("productPrice");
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
    return product.name.contains(query, Qt::CaseInsensitive);
}

int treeCategoryId(const QTreeWidgetItem *item) {
    return item ? item->data(0, Qt::UserRole).toInt() : 0;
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
                selection->addItem(product.name, product.id);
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
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    auto *tabHeader = new QVBoxLayout;
    tabHeader->setSpacing(0);
    auto *navigation = new QHBoxLayout;
    const int inset = Theme::metric("spaceMd");
    navigation->setContentsMargins(inset, 0, inset, 0);
    auto *tabs = new FeedbackTabBar(this);
    tabs->setStyleSheet(Theme::style(Theme::sectionTabs));
    tabs->setAccessibleName("Einkauf");
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->setUsesScrollButtons(true);
    tabs->setIconSize(Theme::iconSize("iconStandard"));
    navigation->addWidget(tabs);
    tabHeader->addLayout(navigation);
    auto *divider = new QWidget(this);
    divider->setFixedHeight(Theme::metric("borderWidth"));
    divider->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    tabHeader->addWidget(divider);
    layout->addLayout(tabHeader);

    auto *pages = new QStackedWidget(this);
    const std::array names{"Einkaufsliste", "Produkte", "Kaufentscheidungen"};
    const std::array icons{Icons::ShoppingList, Icons::BoxProduct, Icons::Favorite};
    for (int index = 0; index < static_cast<int>(names.size()); ++index) {
        tabs->addTab(Icons::get(icons[index]), names[index]);
        auto *page = new QWidget(pages);
        auto *body = new QVBoxLayout(page);
        body->setContentsMargins(0, 0, 0, 0);
        body->setSpacing(Theme::metric("spaceXs"));
        pages->addWidget(page);
    }
    connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);
    layout->addWidget(pages, 1);

    auto &shopping = *static_cast<QVBoxLayout *>(pages->widget(0)->layout());
    shoppingStatus = messageLabel(shopping);
    shoppingEmpty = messageLabel(shopping, "Die Einkaufsliste ist leer.");
    shoppingRows = addRows(shopping, names[0], Qt::ScrollBarAsNeeded);
    shoppingFooter = new QWidget(shopping.parentWidget());
    shoppingFooter->setObjectName("shoppingFooter");
    shoppingFooter->setAttribute(Qt::WA_StyledBackground);
    auto *footerLayout = new QHBoxLayout(shoppingFooter);
    footerLayout->setContentsMargins(inset, Theme::metric("spaceSm"), inset, Theme::metric("spaceSm"));
    footerLayout->setSpacing(Theme::metric("spaceSm"));
    shoppingCounts = new QLabel(shoppingFooter);
    shoppingCounts->setObjectName("shoppingCounts");
    shoppingCounts->setWordWrap(true);
    footerLayout->addWidget(shoppingCounts, 1);
    shoppingTotal = new QLabel(shoppingFooter);
    shoppingTotal->setObjectName("shoppingTotal");
    shoppingTotal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    footerLayout->addWidget(shoppingTotal);
    shoppingFooter->hide();
    shopping.addWidget(shoppingFooter);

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
    productRows = addRows(*productLayout, names[1], Qt::ScrollBarAsNeeded);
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
    decisionNav->setColumnCount(1);
    decisionNav->setHeaderHidden(true);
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
    decisionPage->setMinimumWidth(decisionImageSize.width() + 2 * inset
                                  + decisionPage->style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    auto *detailLayout = new QVBoxLayout(decisionPage);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(0);
    decisionEmpty = messageLabel(*detailLayout, "Keine Kaufentscheidungen vorhanden.");
    decisionRows = addRows(*detailLayout, names[2], Qt::ScrollBarAlwaysOff);
    decisionRows->setAlignment(Qt::Alignment{});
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
    const auto categoryPaths = productCategoryPaths(categories);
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
    const auto aggregate = [&counts](const auto &self, QTreeWidgetItem &item) -> int {
        int count = counts.value(treeCategoryId(&item));
        for (int index = 0; index < item.childCount(); ++index) {
            count += self(self, *item.child(index));
        }
        item.setText(1, QString::number(count));
        return count;
    };
    for (int index = 1; index < categoryTree->topLevelItemCount(); ++index) {
        aggregate(aggregate, *categoryTree->topLevelItem(index));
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

void ShoppingView::appendCatalogProductRow(const ProductSummary &entry, const QString &categoryName) {
    const auto &product = entry.product;
    auto *row = new ListRow(*productRows);
    row->setObjectName("catalogProductRow");
    row->setAttribute(Qt::WA_StyledBackground);
    row->body().addWidget(createProductImage(product.imageId, row, catalogImageSize), 0, Qt::AlignVCenter);
    auto *details = new QGridLayout;
    details->setHorizontalSpacing(Theme::metric("spaceMd"));
    details->setVerticalSpacing(Theme::metric("spaceTight"));
    details->setColumnStretch(0, 1);
    details->setRowMinimumHeight(0, Theme::metric("fontCaption"));
    row->body().addLayout(details, 1);

    if (!categoryName.isEmpty()) {
        auto *category = new QHBoxLayout;
        category->setSpacing(Theme::metric("spaceXs"));
        auto *icon = new QLabel(row);
        icon->setPixmap(Icons::get(Icons::Category).pixmap(Theme::iconSize("iconTiny"), icon->devicePixelRatioF()));
        category->addWidget(icon);
        category->addWidget(singleLine(row, categoryName, "productMetadata"), 1);
        details->addLayout(category, 0, 0);
    }
    details->addWidget(singleLine(row, product.name, "catalogProductName"), 1, 0);

    const bool multiple = entry.sources.size() > 1;
    auto featured = entry.sources.end();
    if (entry.sources.size() == 1) {
        featured = entry.sources.begin();
    } else if (!entry.lowestPrice.isEmpty()) {
        featured = std::ranges::find(entry.sources, entry.lowestPrice, &ProductSource::price);
    }
    if (featured != entry.sources.end()) {
        const auto seller = featured->name.isEmpty() ? QUrl(featured->url).host() : featured->name;
        QString text = seller;
        if (!featured->price.isEmpty()) {
            text = QString("%1 bei %2").arg(euroPrice(featured->price), seller);
            if (multiple) {
                text.prepend("Günstigster Preis: ");
            }
        }
        auto *summary = offerLabel(row, text, featured->url);
        summary->setObjectName("catalogOffer");
        summary->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        details->addWidget(summary, 0, 1);
        details->setColumnStretch(1, 1);
    }

    if (multiple) {
        auto *toggle = new QToolButton(row);
        toggle->setObjectName("catalogOffersToggle");
        toggle->setAutoRaise(true);
        toggle->setCheckable(true);
        const auto count = entry.sources.size();
        QString expand = QString("%1 Angebote (alle anzeigen)").arg(count);
        if (featured != entry.sources.end()) {
            expand = count == 2 ? QString("1 weiteres Angebot (alle anzeigen)")
                                : QString("%1 weitere Angebote (alle anzeigen)").arg(count - 1);
        }
        toggle->setText(expand);
        details->addWidget(toggle, 1, 1, Qt::AlignRight);
        connect(toggle, &QToolButton::toggled, row, [row, toggle, &entry, expand, sources = static_cast<QWidget *>(nullptr)](bool open) mutable {
            if (open && !sources) {
                sources = createCatalogSources(row, entry.sources);
                row->addSection(sources);
            }
            sources->setVisible(open);
            toggle->setText(open ? "Angebote ausblenden" : expand);
        });
    }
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
    labels->addWidget(decisionLabel(card, product.name, "productName"));
    QString price = entry.lowestPrice.isEmpty() ? "Kein Preis" : euroPrice(entry.lowestPrice);
    if (!entry.lowestPrice.isEmpty() && entry.sources.size() > 1) {
        price.prepend("Günstigster Preis: ");
    }
    labels->addWidget(decisionLabel(card, price, "productPrice"));
    if (!note.isEmpty()) {
        labels->addWidget(decisionLabel(card, note, "decisionSecondary"));
    }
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
    clearRows(*productRows);
    QHash<int, QString> categoryNames;
    for (const auto &category : categories) {
        categoryNames.insert(category.id, category.name);
    }
    for (const auto &product : products) {
        appendCatalogProductRow(product, categoryNames.value(product.product.categoryId));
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
        const bool isFood = item.blsFoodId != 0;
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
        if (!isFood) {
            row->body().addWidget(createProductImage(entry ? entry->product.imageId : 0, row, shoppingImageSize),
                                  0, Qt::AlignVCenter);
        }
        auto *name = singleLine(row, item.name, "productName");
        name->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        name->setMinimumWidth(1);
        row->body().addWidget(name, 0, Qt::AlignVCenter);
        if (!isFood && item.quantity) {
            const auto unit = item.quantityUnit == "piece" ? QString("Stk.") : item.quantityUnit;
            auto *quantity = new QLabel(QString("%1 %2").arg(item.quantity).arg(unit), row);
            quantity->setObjectName("shoppingQuantity");
            row->body().addWidget(quantity, 0, Qt::AlignVCenter);
        }
        row->body().addStretch(1);
        if (!isFood) {
            auto *priceLabel = new QLabel(price.isEmpty() ? "—" : euroPrice(price), row);
            priceLabel->setObjectName("productPrice");
            priceLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            row->body().addWidget(priceLabel);
        }

        row->setFocusPolicy(Qt::StrongFocus);
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this, [this, row, item](const QPoint &position) {
            QMenu menu(this);
            const bool enabled = !changingShoppingItems.contains(item.id);
            if (!item.blsFoodId) {
                auto *edit = menu.addAction(Icons::get(Icons::Edit), "Menge bearbeiten",
                                            this, [this, item] { editShoppingQuantity(item); });
                edit->setEnabled(enabled);
            }
            auto *purchase = menu.addAction(Icons::get(Icons::CheckAction), "Als gekauft markieren", this, [this, id = item.id] {
                finishShoppingItem(id, ShoppingListStatus::Purchased);
            });
            purchase->setEnabled(enabled);
            menu.addSeparator();
            auto *remove = menu.addAction(Icons::get(Icons::Delete), "Aus Einkaufsliste entfernen", this, [this, id = item.id] {
                finishShoppingItem(id, ShoppingListStatus::Removed);
            });
            remove->setEnabled(enabled);
            menu.exec(row->mapToGlobal(position));
        });
    };

    const auto appendGroup = [&](const int id, const QString &name) {
        const auto group = groups.constFind(id);
        if (group == groups.cend()) {
            return;
        }
        if (shoppingRows->count()) {
            shoppingRows->addSpacing(Theme::metric("spaceSm"));
        }
        auto *heading = new ListRow(*shoppingRows);
        heading->setObjectName("shoppingGroupHeader");
        heading->setAttribute(Qt::WA_StyledBackground);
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
    const QString summary = shoppingItems.size() == static_cast<size_t>(missingPrices)
        ? QString("Gesamtsumme  —")
        : QString("Gesamtsumme  %1").arg(germanUiLocale().toCurrencyString(total, "€"));
    QString counts = QString("%1 Artikel").arg(shoppingItems.size());
    if (missingPrices > 0) {
        counts += QString(" · %1 ohne Preis").arg(missingPrices);
    }
    shoppingCounts->setText(counts);
    shoppingTotal->setText(summary);
    shoppingFooter->setVisible(!shoppingItems.empty());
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
            if (decision.status != PurchaseDecisionStatus::Open) {
                continue;
            }
            auto *item = new QTreeWidgetItem(decisionNav, {decision.name.simplified()});
            item->setData(0, Qt::UserRole, decision.id);
            item->setToolTip(0, decision.name.toHtmlEscaped());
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
    decisionEmpty->setVisible(!loadingDecisions && decisionNav->topLevelItemCount() == 0);
    if (selected == decisions.end()) {
        return;
    }
    const auto &decision = *selected;
    auto *header = new QWidget(decisionRows->parentWidget());
    header->setObjectName("decisionHeader");
    header->setAttribute(Qt::WA_StyledBackground);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header, &QWidget::customContextMenuRequested, this, [this, header, decision](const QPoint &position) {
        showDecisionMenu(decision, header->mapToGlobal(position));
    });
    const int inset = Theme::metric("spaceMd");
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(inset, inset, inset, inset);
    headerLayout->setSpacing(inset);
    auto *fields = new QVBoxLayout;
    fields->setSpacing(Theme::metric("spaceXs"));
    auto *title = decisionLabel(header, decision.name, "decisionTitle");
    title->setMinimumWidth(1);
    fields->addWidget(title);
    if (!decision.description.isEmpty()) {
        auto *description = decisionLabel(header, decision.description, "decisionSecondary");
        description->setMinimumWidth(1);
        fields->addWidget(description);
    }
    headerLayout->addLayout(fields, 1);
    if (!decision.budget.isEmpty()) {
        auto *budget = new QLabel(euroPrice(decision.budget), header);
        budget->setObjectName("decisionBudget");
        budget->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        headerLayout->addWidget(budget, 0, Qt::AlignVCenter);
    }
    decisionRows->addWidget(header);

    if (decision.candidates.empty()) {
        auto *empty = messageLabel(*decisionRows);
        empty->setContentsMargins(inset, Theme::metric("spaceSm"), inset, 0);
        showMessage(*empty, "Keine Produktkandidaten hinterlegt.");
        decisionRows->addStretch(1);
        return;
    }
    auto *cardContainer = new QWidget(decisionRows->parentWidget());
    cardContainer->setAccessibleName("Produktkandidaten");
    auto *cardSection = new QVBoxLayout(cardContainer);
    cardSection->setContentsMargins(inset, Theme::metric("spaceSm"), inset, inset);
    auto *cards = new FlowLayout;
    cardSection->addLayout(cards);
    for (const auto &entry : products) {
        const auto candidate = std::ranges::find(decision.candidates, entry.product.id, &PurchaseDecisionCandidate::productId);
        if (candidate != decision.candidates.end()) {
            cards->addWidget(createDecisionCard(entry, id, candidate->note, cardContainer));
        }
    }
    decisionRows->addWidget(cardContainer);
    decisionRows->addStretch(1);
}

void ShoppingView::showProductMenu(const Product &product, const int decisionId, const QString &note, const QPoint &position) {
    QMenu menu(this);
    const auto addNoteAction = [&] {
        auto *editNote = menu.addAction(Icons::get(Icons::Edit), note.isEmpty() ? "Notiz hinzufügen" : "Notiz bearbeiten",
                                        this, [this, decisionId, product, note] {
            editDecisionProductNote(decisionId, product, note);
        });
        editNote->setEnabled(!loadingDecisions && !changingDecision);
    };
    auto *add = menu.addAction(Icons::get(Icons::ShoppingList), "Zur Einkaufsliste hinzufügen", this,
                               [this, id = product.id] {
        addToShoppingList(id, ShoppingListSource::Product);
    });
    add->setEnabled(!addingToShopping);
    if (decisionId && note.isEmpty()) {
        addNoteAction();
    }

    auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, id = product.id] {
        openProductEditor(id);
    });
    edit->setEnabled(!openingEditor);
    auto *editSources = menu.addAction(Icons::get(Icons::Link), "Bezugsquellen bearbeiten", this,
                                       [this, id = product.id] { openProductSourcesEditor(id); });
    editSources->setEnabled(!openingEditor);
    if (decisionId && !note.isEmpty()) {
        addNoteAction();
    }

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

    menu.addSeparator();
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, product] { deleteProduct(product); });
    if (decisionId) {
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
    auto *add = menu.addAction(Icons::get(Icons::Add), "Produkt hinzufügen", this,
                               [this, decision] { addDecisionProduct(decision); });
    add->setEnabled(productsReady);
    menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, decision] { editDecision(decision); });
    menu.addSeparator();
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, decision] { deleteDecision(decision); });
    menu.exec(position);
}

void ShoppingView::openProductEditor(const int id, const int categoryId) {
    if (openingEditor) {
        return;
    }
    openingEditor = true;
    if (!id) {
        showEditorWithCategories(Product{.categoryId = categoryId});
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

void ShoppingView::addFood() {
    int requestId = 0;
    QDialog dialog(this);
    dialog.setWindowTitle("Lebensmittel hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *searchRow = new QHBoxLayout;
    layout->addLayout(searchRow);
    auto *searchField = addSearchField(*searchRow, "Lebensmittel suchen");
    auto *foodRow = new QHBoxLayout;
    layout->addLayout(foodRow);
    auto *selection = addFilterComboBox(*foodRow, "Lebensmittel");
    selection->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selection->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    foodRow->setStretch(0, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText("Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(selection, &QComboBox::currentIndexChanged, &dialog, [selection, accept] {
        accept->setEnabled(selection->currentIndex() >= 0);
    });

    const auto load = [this, &dialog, &requestId, searchField, selection, accept] {
        selection->clear();
        selection->setEnabled(false);
        selection->setPlaceholderText("Lebensmittel werden geladen …");
        accept->setEnabled(false);
        apiClient.getFoods(searchField->text().trimmed(), dialog,
            [&requestId, request = ++requestId, selection](auto foods) {
                if (request != requestId) {
                    return;
                }
                if (!foods || foods->empty()) {
                    selection->setPlaceholderText(foods ? "Keine Lebensmittel gefunden"
                                                        : "Lebensmittel konnten nicht geladen werden");
                    return;
                }
                const QSignalBlocker blocker(selection);
                for (const auto &food : *foods) {
                    selection->addItem(food.name, food.id);
                }
                selection->setPlaceholderText("Lebensmittel auswählen");
                selection->setCurrentIndex(-1);
                selection->setEnabled(true);
            });
    };
    connect(searchField, &QLineEdit::textChanged, &dialog, load);
    prepareFormDialog(dialog, *buttons, 520);
    searchField->setFocus();
    load();
    if (execDialog(dialog) == QDialog::Accepted) {
        if (const int foodId = selection->currentData().toInt()) {
            addToShoppingList(foodId, ShoppingListSource::BlsFood);
        }
    }
}

void ShoppingView::createCategory() {
    editCategory(0, 0, {});
}

void ShoppingView::showCategoryMenu(const QPoint &position) {
    const auto *item = categoryTree->itemAt(position);
    if (!item) {
        return;
    }

    const int id = treeCategoryId(item);
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Produkt erstellen", this, [this, id] {
        openProductEditor(0, id);
    });
    if (id) {
        menu.addAction(Icons::get(Icons::Add), "Unterkategorie erstellen", this, [this, id] {
            editCategory(0, id, {});
        });
        menu.addAction(Icons::get(Icons::Edit), "Name bearbeiten", this, [this, id, name = item->text(0)] {
            editCategory(id, 0, name);
        });
        menu.addSeparator();
        menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, id, name = item->text(0)] {
            deleteCategory(id, name);
        });
    }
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

void ShoppingView::addToShoppingList(const int id, const ShoppingListSource source) {
    if (addingToShopping) {
        return;
    }
    addingToShopping = true;
    apiClient.addShoppingListItem(id, source, *this, [this, source](const int status) {
        addingToShopping = false;
        const QString name = source == ShoppingListSource::BlsFood ? "Das Lebensmittel" : "Das Produkt";
        if (status == 201) {
            emit toastRequested("Zur Einkaufsliste hinzugefügt.");
        } else if (status == 409) {
            emit toastRequested(name + " steht bereits auf der Einkaufsliste.");
        } else {
            emit toastRequested(name + " konnte nicht zur Einkaufsliste hinzugefügt werden.");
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
    QComboBox *status = nullptr;
    if (decision.id) {
        status = new QComboBox(&dialog);
        for (const auto value : {PurchaseDecisionStatus::Open, PurchaseDecisionStatus::Decided,
                                 PurchaseDecisionStatus::Discarded}) {
            status->addItem(decisionStatusText(value), static_cast<int>(value));
        }
        status->setCurrentIndex(status->findData(static_cast<int>(decision.status)));
        form->addRow("Status", status);
    }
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
    if (status) {
        decision.status = static_cast<PurchaseDecisionStatus>(status->currentData().toInt());
    }
    changingDecision = true;
    decisionStatus->hide();
    apiClient.savePurchaseDecision(decision, *this, [this, creating = !decision.id, savedStatus = decision.status](const int id) {
        if (id && savedStatus != PurchaseDecisionStatus::Open) {
            if (auto saved = std::ranges::find(decisions, id, &PurchaseDecision::id); saved != decisions.end()) {
                saved->status = savedStatus;
                renderDecisions(0);
            }
        }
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
