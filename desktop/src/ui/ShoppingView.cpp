#include "ShoppingView.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "ProductEditDialog.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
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

QString productPrice(const Product &product) {
    return product.price
        ? germanUiLocale().toString(*product.price, 'g', QLocale::FloatingPointShortest) : QString();
}

bool matchesProduct(const Product &product, const QString &query) {
    return product.name.contains(query, Qt::CaseInsensitive)
        || product.brand.contains(query, Qt::CaseInsensitive) || product.gtin.contains(query);
}

QString decisionStatusText(const PurchaseDecisionStatus status) {
    switch (status) {
        case PurchaseDecisionStatus::Open: return "Offen";
        case PurchaseDecisionStatus::Decided: return "Entschieden";
        case PurchaseDecisionStatus::Discarded: return "Verworfen";
    }
    return {};
}

int chooseAlternative(QWidget *parent, const std::vector<Product> &products, const std::vector<int> &assigned) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Kaufalternative hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *searchRow = new QHBoxLayout;
    layout->addLayout(searchRow);
    auto *search = addSearchField(*searchRow, "Produkte suchen");
    auto *empty = messageLabel(*layout);
    auto *table = makeTable(&dialog, "Verfügbare Produkte", {"Produkt", "Marke", "Referenzpreis"});
    layout->addWidget(table, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText("Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");

    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(table, &QTableWidget::itemSelectionChanged, &dialog, [table, accept] {
        accept->setEnabled(selectedId(*table) != 0);
    });
    QObject::connect(table, &QTableWidget::itemDoubleClicked, &dialog, [&dialog] { dialog.accept(); });
    const auto render = [&products, &assigned, table, empty, search, accept] {
        const QString query = search->text().trimmed();
        table->setRowCount(0);
        for (const auto &product : products) {
            if (std::ranges::find(assigned, product.id) == assigned.end() && matchesProduct(product, query)) {
                appendRow(*table, product.id, {product.name, product.brand, productPrice(product)});
            }
        }
        empty->setText(query.isEmpty() ? "Keine weiteren Produkte verfügbar." : "Keine passenden Produkte gefunden.");
        empty->setVisible(table->rowCount() == 0);
        accept->setEnabled(selectedId(*table) != 0);
    };
    QObject::connect(search, &QLineEdit::textChanged, &dialog, render);
    render();
    prepareFormDialog(dialog, *buttons, 520);
    search->setFocus();
    return execDialog(dialog) == QDialog::Accepted ? selectedId(*table) : 0;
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
    productsTab->setProperty("firstSegment", true);
    auto *decisionsTab = new QPushButton("Kaufentscheidungen", segments);
    auto *modes = new QButtonGroup(segments);
    for (auto *button : {shoppingTab, productsTab, decisionsTab}) {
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
    auto *decisionPage = new QWidget(pages);
    pages->addWidget(shopping);
    pages->addWidget(catalog);
    pages->addWidget(decisionPage);
    layout->addWidget(pages, 1);
    connect(shoppingTab, &QPushButton::clicked, pages, [pages, shopping] { pages->setCurrentWidget(shopping); });
    connect(productsTab, &QPushButton::clicked, pages, [pages, catalog] { pages->setCurrentWidget(catalog); });
    connect(decisionsTab, &QPushButton::clicked, pages, [pages, decisionPage] {
        pages->setCurrentWidget(decisionPage);
    });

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

    auto *decisionsLayout = new QVBoxLayout(decisionPage);
    auto *decisionActions = new QHBoxLayout;
    decisionsLayout->addLayout(decisionActions);
    decisionFilter = addFilterComboBox(*decisionActions, "Status der Kaufentscheidungen");
    decisionFilter->addItems({"Offen", "Abgeschlossen"});
    auto *refreshDecisions = new QPushButton("Aktualisieren", decisionPage);
    createDecisionButton = new QPushButton(Icons::get(Icons::Add), "Kaufentscheidung erstellen", decisionPage);
    editDecisionButton = new QPushButton(Icons::get(Icons::Edit), "Bearbeiten", decisionPage);
    finishDecisionButton = new QPushButton(Icons::get(Icons::Check), "Abschließen", decisionPage);
    decisionActions->addWidget(refreshDecisions);
    decisionActions->addStretch();
    decisionActions->addWidget(createDecisionButton);
    decisionActions->addWidget(editDecisionButton);
    decisionActions->addWidget(finishDecisionButton);
    auto *finishMenu = new QMenu(finishDecisionButton);
    finishMenu->addAction("Als entschieden abschließen", this, [this] {
        finishDecision(PurchaseDecisionStatus::Decided);
    });
    finishMenu->addAction("Verwerfen", this, [this] { finishDecision(PurchaseDecisionStatus::Discarded); });
    finishDecisionButton->setMenu(finishMenu);

    decisionStatus = messageLabel(*decisionsLayout);
    decisionStatus->hide();
    decisionTable = makeTable(decisionPage, "Kaufentscheidungen", {"Kaufentscheidung", "Status"});
    decisionsLayout->addWidget(decisionTable, 1);
    decisionDescription = messageLabel(*decisionsLayout);
    decisionDescription->setTextFormat(Qt::PlainText);
    comparisonEmpty = messageLabel(*decisionsLayout);
    comparisonTable = makeTable(decisionPage, "Kaufalternativen", {"Produkt", "Bild", "Marke", "Referenzpreis"});
    comparisonTable->setIconSize(QSize(48, 48));
    comparisonTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    comparisonTable->setColumnWidth(1, 68);
    comparisonTable->verticalHeader()->setDefaultSectionSize(58);
    decisionsLayout->addWidget(comparisonTable, 2);
    auto *alternativeActions = new QHBoxLayout;
    addAlternativeButton = new QPushButton(Icons::get(Icons::Add), "Produkt hinzufügen …", decisionPage);
    removeAlternativeButton = new QPushButton(Icons::get(Icons::Delete), "Zuordnung entfernen", decisionPage);
    addAlternativeToListButton = new QPushButton(Icons::get(Icons::Add), "Zur Einkaufsliste", decisionPage);
    alternativeActions->addWidget(addAlternativeButton);
    alternativeActions->addWidget(removeAlternativeButton);
    alternativeActions->addStretch();
    alternativeActions->addWidget(addAlternativeToListButton);
    decisionsLayout->addLayout(alternativeActions);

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
    connect(addToList, &QPushButton::clicked, this, [this] {
        addProductToShoppingList(selectedId(*productTable), *productStatus);
    });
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
    const auto refreshDecisionPage = [this] {
        decisionStatus->hide();
        loadDecisions();
        loadProducts();
    };
    connect(refreshDecisions, &QPushButton::clicked, this, refreshDecisionPage);
    connect(decisionFilter, &QComboBox::currentIndexChanged, this, [this] { renderDecisions(0); });
    connect(decisionTable, &QTableWidget::itemSelectionChanged, this, &ShoppingView::renderDecisionProducts);
    connect(comparisonTable, &QTableWidget::itemSelectionChanged, this, &ShoppingView::updateActions);
    connect(createDecisionButton, &QPushButton::clicked, this, [this] { editDecision({}); });
    connect(editDecisionButton, &QPushButton::clicked, this, [this] {
        if (const auto *decision = selectedDecision()) {
            editDecision(*decision);
        }
    });
    connect(addAlternativeButton, &QPushButton::clicked, this, [this] { changeDecisionProduct(true); });
    connect(removeAlternativeButton, &QPushButton::clicked, this, [this] { changeDecisionProduct(false); });
    connect(addAlternativeToListButton, &QPushButton::clicked, this, [this] {
        addProductToShoppingList(selectedId(*comparisonTable), *decisionStatus);
    });
    connect(pages, &QStackedWidget::currentChanged, this, [this, pages, shopping, decisionPage, refreshDecisionPage] {
        if (pages->currentWidget() == shopping) {
            loadShoppingList();
        } else if (pages->currentWidget() == decisionPage) {
            refreshDecisionPage();
        }
    });

    renderDecisionProducts();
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
            decisionStatus->setText(productStatus->text());
            decisionStatus->show();
            return;
        }
        products = std::move(*received);
        productsReady = true;
        renderProducts();
        renderDecisionProducts();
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
        if (!matchesProduct(product, query)) {
            continue;
        }
        const auto category = std::ranges::find(categories, product.categoryId, &ProductCategory::id);
        const QString rating = product.rating ? QString("%1 / 5").arg(product.rating) : QString();
        appendRow(*productTable, product.id, {product.name, product.brand,
            category == categories.end() ? QString() : category->name, productPrice(product), rating}, selected);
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
    const auto *decision = selectedDecision();
    const bool decisionIdle = !loadingDecisions && !changingDecision;
    const bool alternativeSelected = selectedId(*comparisonTable) != 0;
    createDecisionButton->setEnabled(decisionIdle);
    editDecisionButton->setEnabled(decision && decisionIdle);
    finishDecisionButton->setEnabled(decision && decisionIdle && decision->status == PurchaseDecisionStatus::Open);
    addAlternativeButton->setEnabled(decision && decisionIdle && productsReady);
    removeAlternativeButton->setEnabled(decision && decisionIdle && alternativeSelected);
    addAlternativeToListButton->setEnabled(decision && decisionIdle && alternativeSelected && !changingShopping);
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

void ShoppingView::addProductToShoppingList(const int id, QLabel &statusLabel) {
    if (!id || changingShopping) {
        return;
    }
    changingShopping = true;
    updateActions();
    apiClient.addShoppingListItem(id, *this, [this, &statusLabel](const int status) {
        changingShopping = false;
        updateActions();
        statusLabel.setText(status == 201 ? "Zur Einkaufsliste hinzugefügt."
                                             : "Das Produkt konnte nicht zur Einkaufsliste hinzugefügt werden.");
        statusLabel.show();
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

const PurchaseDecision *ShoppingView::selectedDecision() const {
    const auto found = std::ranges::find(decisions, selectedId(*decisionTable), &PurchaseDecision::id);
    return found == decisions.end() ? nullptr : &*found;
}

void ShoppingView::loadDecisions(const int selected) {
    loadingDecisions = true;
    updateActions();
    const int request = ++decisionRequest;
    apiClient.getPurchaseDecisions(*this, [this, request, selected](std::optional<std::vector<PurchaseDecision>> received) {
        if (request != decisionRequest) {
            return;
        }
        loadingDecisions = false;
        if (!received) {
            decisionStatus->setText("Die Kaufentscheidungen konnten nicht geladen werden.");
            decisionStatus->show();
            updateActions();
            return;
        }
        const int keepSelection = selected ? selected : selectedId(*decisionTable);
        decisions = std::move(*received);
        renderDecisions(keepSelection);
    });
}

void ShoppingView::renderDecisions(const int selected) {
    const QSignalBlocker selection(*decisionTable);
    const bool showClosed = decisionFilter->currentIndex() == 1;
    decisionTable->setRowCount(0);
    for (const auto &decision : decisions) {
        if ((decision.status != PurchaseDecisionStatus::Open) == showClosed) {
            appendRow(*decisionTable, decision.id, {decision.name, decisionStatusText(decision.status)}, selected);
        }
    }
    if (!selectedId(*decisionTable) && decisionTable->rowCount()) {
        decisionTable->setCurrentCell(0, 0);
        decisionTable->selectRow(0);
    }
    renderDecisionProducts();
}

void ShoppingView::renderDecisionProducts() {
    const QSignalBlocker selection(*comparisonTable);
    const int version = ++comparisonVersion;
    const int selected = selectedId(*comparisonTable);
    comparisonTable->setRowCount(0);
    const auto *decision = selectedDecision();
    decisionDescription->setText(decision ? decision->description : QString());
    decisionDescription->setVisible(!decisionDescription->text().isEmpty());
    comparisonTable->setVisible(decision != nullptr);
    if (decision) {
        for (const auto &product : products) {
            if (std::ranges::find(decision->productIds, product.id) == decision->productIds.end()) {
                continue;
            }
            const int row = comparisonTable->rowCount();
            appendRow(*comparisonTable, product.id, {product.name, {}, product.brand, productPrice(product)}, selected);
            if (product.imageId) {
                apiClient.getMediaThumbnail(product.imageId, *this, [this, row, version](const QPixmap &image) {
                    if (version == comparisonVersion && !image.isNull()) {
                        comparisonTable->item(row, 1)->setIcon(QIcon(image));
                    }
                });
            }
        }
    }
    if (decision && productsReady) {
        comparisonEmpty->setText("Dieser Kaufentscheidung sind keine Produkte zugeordnet.");
    } else if (decision) {
        comparisonEmpty->clear();
    } else {
        comparisonEmpty->setText(decisionFilter->currentIndex() == 0 ? "Keine offenen Kaufentscheidungen."
                                                                   : "Keine abgeschlossenen Kaufentscheidungen.");
    }
    comparisonEmpty->setVisible(comparisonTable->rowCount() == 0 && !comparisonEmpty->text().isEmpty());
    updateActions();
}

void ShoppingView::editDecision(PurchaseDecision decision) {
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
    const bool creating = decision.id == 0;
    changingDecision = true;
    decisionStatus->hide();
    updateActions();
    apiClient.savePurchaseDecision(decision, *this, [this, creating](const int id) {
        if (id && creating) {
            decisionFilter->setCurrentIndex(0);
        }
        finishDecisionChange(id != 0, "Die Kaufentscheidung konnte nicht gespeichert werden.", id);
    });
}

void ShoppingView::finishDecision(const PurchaseDecisionStatus status) {
    const auto *decision = selectedDecision();
    if (!decision || !finishDecisionButton->isEnabled()) {
        return;
    }
    changingDecision = true;
    decisionStatus->hide();
    updateActions();
    apiClient.finishPurchaseDecision(decision->id, status, *this, [this](const bool success) {
        finishDecisionChange(success, "Die Kaufentscheidung konnte nicht abgeschlossen werden.");
    });
}

void ShoppingView::changeDecisionProduct(const bool add) {
    const auto *decision = selectedDecision();
    if (!decision) {
        return;
    }
    const int decisionId = decision->id;
    const int productId = add ? chooseAlternative(this, products, std::vector(decision->productIds))
                              : selectedId(*comparisonTable);
    if (!productId) {
        return;
    }
    changingDecision = true;
    decisionStatus->hide();
    updateActions();
    apiClient.changePurchaseDecisionProduct(decisionId, productId, add, *this, [this, decisionId, add](const bool success) {
        finishDecisionChange(success, add ? "Das Produkt konnte nicht zugeordnet werden."
                                          : "Die Produktzuordnung konnte nicht entfernt werden.", decisionId);
    });
}

void ShoppingView::finishDecisionChange(const bool success, const QString &error, const int selected) {
    changingDecision = false;
    if (success) {
        loadDecisions(selected);
    } else {
        decisionStatus->setText(error);
        decisionStatus->show();
        updateActions();
    }
}
