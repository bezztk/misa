#include "ShoppingView.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "ProductEditDialog.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QButtonGroup>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
QTableWidget *makeTable(QWidget *parent, const QString &name, const QStringList &columns) {
    auto *table = new QTableWidget(0, columns.size(), parent);
    table->setAccessibleName(name);
    table->setHorizontalHeaderLabels(columns);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setFrameShape(QFrame::NoFrame);
    table->setShowGrid(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setStyleSheet(Theme::style(Theme::learningTable));
    return table;
}

int selectedId(const QTableWidget &table) {
    const auto *selected = table.item(table.currentRow(), 0);
    return selected && selected->isSelected() ? selected->data(Qt::UserRole).toInt() : 0;
}

void appendRow(QTableWidget &table, const int id, const QStringList &columns, const int selected = 0) {
    const int row = table.rowCount();
    table.insertRow(row);
    for (int column = 0; column < columns.size(); ++column) {
        table.setItem(row, column, new QTableWidgetItem(columns[column]));
    }
    table.item(row, 0)->setData(Qt::UserRole, id);
    if (id == selected) {
        table.setCurrentCell(row, 0);
        table.selectRow(row);
    }
}

QLabel *messageLabel(QVBoxLayout &layout) {
    auto *label = new QLabel(layout.parentWidget());
    label->setWordWrap(true);
    layout.addWidget(label);
    return label;
}
}

ShoppingView::ShoppingView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, Theme::metric("spaceXl"), 0, 0);
    auto *segments = new QWidget(this);
    segments->setStyleSheet(Theme::style(Theme::navigationSegments));
    auto *segmentLayout = new QHBoxLayout(segments);
    segmentLayout->setContentsMargins(0, 0, 0, 0);
    segmentLayout->setSpacing(0);
    auto *shoppingTab = new QPushButton("Einkaufsliste", segments);
    shoppingTab->setProperty("firstSegment", true);
    auto *productsTab = new QPushButton("Produkte", segments);
    auto *modes = new QButtonGroup(segments);
    for (auto *button : {shoppingTab, productsTab}) {
        button->setCheckable(true);
        button->setFixedSize(138, 32);
        segmentLayout->addWidget(button);
        modes->addButton(button);
    }
    shoppingTab->setChecked(true);
    layout->addWidget(segments, 0, Qt::AlignHCenter);

    auto *pages = new QStackedWidget(this);
    auto *shopping = new QWidget(pages);
    auto *catalog = new QWidget(pages);
    pages->addWidget(shopping);
    pages->addWidget(catalog);
    layout->addWidget(pages, 1);
    connect(shoppingTab, &QPushButton::clicked, pages, [pages, shopping] { pages->setCurrentWidget(shopping); });
    connect(productsTab, &QPushButton::clicked, pages, [pages, catalog] { pages->setCurrentWidget(catalog); });

    auto *shoppingLayout = new QVBoxLayout(shopping);
    auto *shoppingActions = new QHBoxLayout;
    auto *chooseProduct = new QPushButton(Icons::get(Icons::Add), "Produkt hinzufügen …", shopping);
    auto *refreshShopping = new QPushButton("Aktualisieren", shopping);
    purchaseButton = new QPushButton(Icons::get(Icons::Check), "Als gekauft markieren", shopping);
    removeButton = new QPushButton(Icons::get(Icons::Delete), "Entfernen", shopping);
    shoppingActions->addWidget(chooseProduct);
    shoppingActions->addWidget(refreshShopping);
    shoppingActions->addStretch();
    shoppingActions->addWidget(purchaseButton);
    shoppingActions->addWidget(removeButton);
    shoppingLayout->addLayout(shoppingActions);
    shoppingStatus = messageLabel(*shoppingLayout);
    shoppingStatus->hide();
    shoppingEmpty = messageLabel(*shoppingLayout);
    shoppingEmpty->setText("Die Einkaufsliste ist leer.");
    shoppingEmpty->hide();
    shoppingTable = makeTable(shopping, "Einkaufsliste", {"Produkt", "Marke"});
    shoppingLayout->addWidget(shoppingTable, 1);

    auto *catalogLayout = new QVBoxLayout(catalog);
    auto *searchRow = new QHBoxLayout;
    catalogLayout->addLayout(searchRow);
    search = addSearchField(*searchRow, "Produkte suchen");
    auto *refresh = new QPushButton("Aktualisieren", catalog);
    searchRow->addWidget(refresh);
    auto *catalogActions = new QHBoxLayout;
    createProductButton = new QPushButton(Icons::get(Icons::Add), "Produkt erstellen", catalog);
    importProductButton = new QPushButton(Icons::get(Icons::Download), "Per GTIN abrufen …", catalog);
    categoryButton = new QPushButton(Icons::get(Icons::Category), "Kategorie erstellen", catalog);
    catalogActions->addWidget(createProductButton);
    catalogActions->addWidget(importProductButton);
    catalogActions->addWidget(categoryButton);
    catalogActions->addStretch();
    catalogLayout->addLayout(catalogActions);
    productStatus = messageLabel(*catalogLayout);
    productStatus->hide();
    productEmpty = messageLabel(*catalogLayout);
    productEmpty->hide();
    productTable = makeTable(catalog, "Produkte", {"Produkt", "Marke", "Kategorie", "Referenzpreis", "Bewertung"});
    catalogLayout->addWidget(productTable, 1);
    auto *selectionActions = new QHBoxLayout;
    editButton = new QPushButton(Icons::get(Icons::Edit), "Bearbeiten", catalog);
    addToList = new QPushButton(Icons::get(Icons::Add), "Zur Einkaufsliste", catalog);
    selectionActions->addStretch();
    selectionActions->addWidget(editButton);
    selectionActions->addWidget(addToList);
    catalogLayout->addLayout(selectionActions);

    connect(chooseProduct, &QPushButton::clicked, this, [productsTab, this] {
        productsTab->click();
        search->setFocus();
    });
    connect(refreshShopping, &QPushButton::clicked, this, [this] {
        shoppingStatus->hide();
        loadShoppingList();
    });
    connect(purchaseButton, &QPushButton::clicked, this, [this] {
        finishSelectedItem(ShoppingListStatus::Purchased);
    });
    connect(removeButton, &QPushButton::clicked, this, [this] {
        finishSelectedItem(ShoppingListStatus::Removed);
    });
    connect(shoppingTable, &QTableWidget::itemSelectionChanged, this, &ShoppingView::updateActions);
    connect(productTable, &QTableWidget::itemSelectionChanged, this, &ShoppingView::updateActions);
    connect(productTable, &QTableWidget::itemDoubleClicked, this, [this] { editProduct(); });
    connect(editButton, &QPushButton::clicked, this, &ShoppingView::editProduct);
    connect(addToList, &QPushButton::clicked, this, &ShoppingView::addSelectedProduct);
    connect(search, &QLineEdit::textChanged, this, &ShoppingView::renderProducts);
    connect(createProductButton, &QPushButton::clicked, this, [this] { openEditor({}); });
    connect(importProductButton, &QPushButton::clicked, this, [this] {
        if (auto preview = showProductLookupDialog(this, this->apiClient)) {
            openEditor(std::move(*preview));
        }
    });
    connect(categoryButton, &QPushButton::clicked, this, &ShoppingView::createCategory);
    connect(refresh, &QPushButton::clicked, this, [this] {
        productStatus->hide();
        loadProducts();
        loadCategories();
    });
    connect(pages, &QStackedWidget::currentChanged, this, [this](const int index) {
        if (index == 0) {
            loadShoppingList();
        }
    });

    updateActions();
    loadProducts();
    loadCategories();
    loadShoppingList();
}

void ShoppingView::loadProducts() {
    const int request = ++productRequest;
    apiClient.getProducts(*this, [this, request](std::optional<std::vector<Product>> received) {
        if (request != productRequest) {
            return;
        }
        if (!received) {
            productStatus->setText("Die Produkte konnten nicht geladen werden.");
            productStatus->show();
            return;
        }
        products = std::move(*received);
        renderProducts();
    });
}

void ShoppingView::loadCategories() {
    categoriesReady = false;
    updateActions();
    const int request = ++categoryRequest;
    apiClient.getProductCategories(*this, [this, request](std::optional<std::vector<ProductCategory>> received) {
        if (request != categoryRequest) {
            return;
        }
        if (!received) {
            productStatus->setText("Die Produktkategorien konnten nicht geladen werden.");
            productStatus->show();
            return;
        }
        categories = std::move(*received);
        categoriesReady = true;
        renderProducts();
    });
}

void ShoppingView::loadShoppingList() {
    const int request = ++shoppingRequest;
    apiClient.getShoppingList(*this, [this, request](std::optional<std::vector<ShoppingListItem>> received) {
        if (request != shoppingRequest) {
            return;
        }
        if (!received) {
            shoppingStatus->setText("Die Einkaufsliste konnte nicht geladen werden.");
            shoppingStatus->show();
            return;
        }
        const int selected = selectedId(*shoppingTable);
        shoppingTable->setRowCount(0);
        for (const auto &item : *received) {
            appendRow(*shoppingTable, item.id, {item.name, item.brand}, selected);
        }
        shoppingEmpty->setVisible(received->empty());
        updateActions();
    });
}

void ShoppingView::renderProducts() {
    const int selected = selectedId(*productTable);
    const QString query = search->text().trimmed();
    productTable->setRowCount(0);
    for (const auto &product : products) {
        if (!product.name.contains(query, Qt::CaseInsensitive)
            && !product.brand.contains(query, Qt::CaseInsensitive) && !product.gtin.contains(query)) {
            continue;
        }
        const auto category = std::ranges::find(categories, product.categoryId, &ProductCategory::id);
        const QString price = product.price
            ? germanUiLocale().toString(*product.price, 'g', QLocale::FloatingPointShortest) : QString();
        const QString rating = product.rating ? QString("%1 / 5").arg(product.rating) : QString();
        appendRow(*productTable, product.id, {product.name, product.brand,
            category == categories.end() ? QString() : category->name, price, rating}, selected);
    }
    productEmpty->setText(query.isEmpty() ? "Noch keine Produkte vorhanden." : "Keine passenden Produkte gefunden.");
    productEmpty->setVisible(productTable->rowCount() == 0);
    updateActions();
}

void ShoppingView::updateActions() {
    const bool productSelected = selectedId(*productTable) != 0;
    const bool canOpenEditor = categoriesReady && !openingEditor;
    createProductButton->setEnabled(canOpenEditor);
    importProductButton->setEnabled(canOpenEditor);
    editButton->setEnabled(productSelected && canOpenEditor);
    addToList->setEnabled(productSelected && !changingShopping);
    const bool itemSelected = selectedId(*shoppingTable) && !changingShopping;
    purchaseButton->setEnabled(itemSelected);
    removeButton->setEnabled(itemSelected);
}

void ShoppingView::createCategory() {
    const auto name = showTextInputDialog(this, "Produktkategorie erstellen", "Name");
    if (!name || name->trimmed().isEmpty()) {
        return;
    }
    productStatus->hide();
    categoryButton->setEnabled(false);
    apiClient.createProductCategory(name->trimmed(), *this, [this](const int id) {
        categoryButton->setEnabled(true);
        if (id) {
            loadCategories();
            return;
        }
        productStatus->setText("Die Kategorie konnte nicht erstellt werden.");
        productStatus->show();
    });
}

void ShoppingView::openEditor(ProductImportPreview value) {
    if (showProductEditDialog(this, apiClient, std::move(value), categories)) {
        productStatus->hide();
        loadProducts();
        loadShoppingList();
    }
}

void ShoppingView::editProduct() {
    if (!editButton->isEnabled()) {
        return;
    }
    const auto found = std::ranges::find(products, selectedId(*productTable), &Product::id);
    if (found == products.end()) {
        return;
    }
    openingEditor = true;
    updateActions();
    productStatus->hide();
    const Product product = *found;
    apiClient.getFoodItem(product.id, *this, [this, product](const bool success, QJsonObject nutrition) {
        openingEditor = false;
        updateActions();
        if (!success || !categoriesReady) {
            productStatus->setText(!success ? "Die Nährwerte konnten nicht geladen werden."
                                             : "Die Produktkategorien werden noch geladen.");
            productStatus->show();
            return;
        }
        openEditor({product, std::move(nutrition), {}, {}});
    });
}

void ShoppingView::addSelectedProduct() {
    const int id = selectedId(*productTable);
    if (!id || changingShopping) {
        return;
    }
    changingShopping = true;
    updateActions();
    apiClient.addShoppingListItem(id, *this, [this](const int status) {
        changingShopping = false;
        updateActions();
        productStatus->setText(status == 201 ? "Zur Einkaufsliste hinzugefügt."
                                             : "Das Produkt konnte nicht zur Einkaufsliste hinzugefügt werden.");
        productStatus->show();
        if (status == 201) {
            shoppingStatus->hide();
            loadShoppingList();
        }
    });
}

void ShoppingView::finishSelectedItem(const ShoppingListStatus status) {
    const int id = selectedId(*shoppingTable);
    if (!id || changingShopping) {
        return;
    }
    changingShopping = true;
    updateActions();
    shoppingStatus->hide();
    apiClient.finishShoppingListItem(id, status, *this, [this, id](const int code) {
        changingShopping = false;
        if (code == 204) {
            // Remove this row immediately so repeated clicks cannot finish the same entry.
            for (int row = 0; row < shoppingTable->rowCount(); ++row) {
                if (shoppingTable->item(row, 0)->data(Qt::UserRole).toInt() == id) {
                    shoppingTable->removeRow(row);
                    break;
                }
            }
            shoppingTable->clearSelection();
            shoppingEmpty->setVisible(shoppingTable->rowCount() == 0);
        } else {
            shoppingStatus->setText("Der Status konnte nicht geändert werden.");
            shoppingStatus->show();
        }
        loadShoppingList();
        updateActions();
    });
}
