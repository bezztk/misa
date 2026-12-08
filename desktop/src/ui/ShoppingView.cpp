#include "ShoppingView.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "ProductEditDialog.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmapCache>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace {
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

bool matchesProduct(const Product &product, const QString &query) {
    return product.name.contains(query, Qt::CaseInsensitive)
        || product.brand.contains(query, Qt::CaseInsensitive) || product.gtin.contains(query);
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

int chooseProduct(QWidget *parent, const std::vector<Product> &products, const std::vector<int> &assigned) {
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
        for (const auto &product : products) {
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
    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(inset, 0, inset, 0);
    catalog.addLayout(searchRow);
    search = addSearchField(*searchRow, "Produkte suchen");
    productStatus = messageLabel(catalog);
    productEmpty = messageLabel(catalog);
    productRows = addRows(catalog, names[1]);
    connect(search, &QLineEdit::textChanged, this, &ShoppingView::filterProducts);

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
    apiClient.getProducts(*this, [this, request](std::optional<std::vector<Product>> received) {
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
        renderProducts();
        renderShoppingList();
        renderDecisions();
    });
}

void ShoppingView::loadCategories(QListWidget *categoryList) {
    const int request = ++categoryRequest;
    apiClient.getProductCategories(*this, [this, request, list = QPointer(categoryList)](
                                         std::optional<std::vector<ProductCategory>> received) {
        if (request != categoryRequest) {
            return;
        }
        if (!received) {
            if (list) {
                QMessageBox::warning(list->window(), "Kategorieverwaltung", "Die Kategorien konnten nicht geladen werden.");
            } else {
                showMessage(*productStatus, "Die Produktkategorien konnten nicht geladen werden.");
            }
            return;
        }
        categories = std::move(*received);
        renderProducts();
        if (!list) {
            return;
        }
        const auto *selected = list->currentItem();
        const int selectedId = selected ? selected->data(Qt::UserRole).toInt() : 0;
        list->clear();
        for (const auto &category : categories) {
            auto *item = new QListWidgetItem(category.name, list);
            item->setData(Qt::UserRole, category.id);
            if (category.id == selectedId) {
                list->setCurrentItem(item);
            }
        }
    });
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

QWidget *ShoppingView::createProductImage(const int imageId, QWidget *parent) {
    auto *image = new MediaImage(parent, Qt::KeepAspectRatio);
    image->setFixedSize(112, 80);
    image->setAccessibleName("Produktbild vergrößern");
    image->enableExpandHover();
    const auto cacheKey = QString("product-thumbnail:%1").arg(imageId);
    QPixmap thumbnail;
    if (QPixmapCache::find(cacheKey, &thumbnail)) {
        image->setPixmap(thumbnail);
    } else {
        image->hide();
        apiClient.getMediaThumbnail(imageId, *image, [image, cacheKey](const QPixmap &received) {
            if (!received.isNull()) {
                QPixmapCache::insert(cacheKey, received);
                image->setPixmap(received);
                image->show();
            }
        });
    }
    connect(image, &MediaImage::clicked, this, [this, imageId] { showMediaAssetImage(this, apiClient, imageId); });
    return image;
}

void ShoppingView::appendProductRow(QVBoxLayout &list, const Product &product, const int decisionId) {
    auto *row = new ListRow(list, decisionId != 0);
    if (product.imageId) {
        row->body().addWidget(createProductImage(product.imageId, row));
    }
    auto *labels = new QVBoxLayout;
    labels->setSpacing(0);
    labels->addWidget(rowLabel(row, product.name, "font-size: ${fontBody}px;"));
    QStringList details;
    if (!product.brand.isEmpty()) {
        details << product.brand;
    }
    if (!decisionId) {
        const auto category = std::ranges::find(categories, product.categoryId, &ProductCategory::id);
        if (category != categories.end()) {
            details << category->name;
        }
    }
    if (product.price) {
        details << QString("Referenzpreis %1").arg(
            germanUiLocale().toString(*product.price, 'g', QLocale::FloatingPointShortest));
    }
    if (!decisionId && product.rating) {
        details << QString("Bewertung %1 / 5").arg(product.rating);
    }
    if (!details.isEmpty()) {
        labels->addWidget(rowLabel(row, details.join(" · "), "font-size: ${fontCaption}px; color: ${textSecondary};"));
    }
    row->body().addLayout(labels, 1);
    row->setFocusPolicy(Qt::StrongFocus);
    row->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(row, &QWidget::customContextMenuRequested, this, [this, row, product, decisionId](const QPoint &position) {
        showProductMenu(product, decisionId, row->mapToGlobal(position));
    });
}

void ShoppingView::renderProducts() {
    clearRows(*productRows);
    for (const auto &product : products) {
        appendProductRow(*productRows, product);
    }
    filterProducts();
}

void ShoppingView::filterProducts() {
    const auto query = search->text().trimmed();
    bool hasMatch = false;
    for (int index = 0; index < productRows->count(); ++index) {
        auto *row = static_cast<ListRow *>(productRows->itemAt(index)->widget());
        const bool matches = matchesProduct(products[index], query);
        row->setVisible(matches);
        row->setSeparated(hasMatch);
        hasMatch |= matches;
    }
    productEmpty->setText(query.isEmpty() ? "Noch keine Produkte vorhanden." : "Keine passenden Produkte gefunden.");
    productEmpty->setVisible(productsReady && !hasMatch);
}

void ShoppingView::renderShoppingList() {
    clearRows(*shoppingRows);
    for (const auto &item : shoppingItems) {
        auto *row = new ListRow(*shoppingRows);
        const auto product = std::ranges::find(products, item.productId, &Product::id);
        if (product != products.end() && product->imageId) {
            row->body().addWidget(createProductImage(product->imageId, row));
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

        for (const auto &product : products) {
            if (std::ranges::find(decision.productIds, product.id) != decision.productIds.end()) {
                appendProductRow(*decisionRows, product, decision.id);
            }
        }
    }
}

void ShoppingView::showProductMenu(const Product &product, const int decisionId, const QPoint &position) {
    QMenu menu(this);
    auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, product] {
        openProductEditor({product, {}, {}, {}});
    });
    edit->setEnabled(!openingEditor);
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, product] { deleteProduct(product); });
    auto *add = menu.addAction(Icons::get(Icons::ShoppingList), "Zur Einkaufsliste hinzufügen", this,
                               [this, id = product.id, decisionId] {
        addProductToShoppingList(id, decisionId ? *decisionStatus : *productStatus);
    });
    add->setEnabled(!addingToShopping);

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
    openProductEditor({});
}

void ShoppingView::importProduct() {
    if (openingEditor) {
        return;
    }
    if (auto preview = showProductLookupDialog(this, apiClient)) {
        openProductEditor(std::move(*preview));
    }
}

void ShoppingView::openProductEditor(ProductImportPreview value) {
    if (openingEditor) {
        return;
    }
    openingEditor = true;
    const int id = value.product.id;
    if (!id) {
        showEditorWithCategories(std::move(value));
        return;
    }
    apiClient.getFoodItem(id, *this, [this, value = std::move(value)](const bool success, QJsonObject nutrition) mutable {
        if (!success) {
            openingEditor = false;
            QMessageBox::warning(this, "Produkt bearbeiten", "Die Nährwerte konnten nicht geladen werden.");
            return;
        }
        value.nutrition = std::move(nutrition);
        showEditorWithCategories(std::move(value));
    });
}

void ShoppingView::showEditorWithCategories(ProductImportPreview value) {
    apiClient.getProductCategories(*this, [this, value = std::move(value)](
                                         std::optional<std::vector<ProductCategory>> received) mutable {
        if (!received) {
            openingEditor = false;
            QMessageBox::warning(this, "Produkt", "Die Produktkategorien konnten nicht geladen werden.");
            return;
        }
        const bool changed = showProductEditDialog(this, apiClient, std::move(value), *received);
        openingEditor = false;
        if (changed) {
            productStatus->hide();
            decisionStatus->hide();
            loadProducts();
            loadShoppingList();
        }
    });
}

void ShoppingView::manageCategories() {
    QDialog dialog(this);
    dialog.setWindowTitle("Produktkategorien verwalten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *list = new QListWidget(&dialog);
    list->setAccessibleName("Produktkategorien");
    list->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(list);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    auto *add = buttons->addButton("Erstellen", QDialogButtonBox::ActionRole);
    auto *rename = buttons->addButton("Umbenennen", QDialogButtonBox::ActionRole);
    auto *remove = buttons->addButton("Löschen", QDialogButtonBox::ActionRole);
    rename->setEnabled(false);
    remove->setEnabled(false);
    connect(list, &QListWidget::currentItemChanged, &dialog, [rename, remove](const QListWidgetItem *item) {
        rename->setEnabled(item != nullptr);
        remove->setEnabled(item != nullptr);
    });

    const auto finish = [this, list = QPointer(list)](const bool success) {
        if (list) {
            list->window()->setEnabled(true);
        }
        if (success) {
            productStatus->hide();
            loadCategories(list);
        } else {
            QMessageBox::warning(list ? list->window() : this, "Kategorieverwaltung",
                                 "Die Änderung konnte nicht gespeichert werden.");
        }
    };
    const auto save = [this, &dialog, finish](const int id, const QString &currentName) {
        const auto name = showTextInputDialog(&dialog, id ? "Produktkategorie umbenennen" : "Produktkategorie erstellen",
                                              "Name", id ? "Speichern" : "Erstellen", currentName);
        if (name && !name->trimmed().isEmpty()) {
            dialog.setEnabled(false);
            apiClient.saveProductCategory(id, name->trimmed(), *this, finish);
        }
    };
    connect(add, &QPushButton::clicked, &dialog, [save] { save(0, {}); });
    connect(rename, &QPushButton::clicked, &dialog, [list, save] {
        if (const auto *item = list->currentItem()) {
            save(item->data(Qt::UserRole).toInt(), item->text());
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, &dialog, list, finish] {
        const auto *item = list->currentItem();
        if (!item) {
            return;
        }
        const int id = item->data(Qt::UserRole).toInt();
        if (confirmDelete(&dialog, "Produktkategorie löschen", item->text())) {
            dialog.setEnabled(false);
            apiClient.deleteProductCategory(id, *this, finish);
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    loadCategories(list);
    prepareFormDialog(dialog, *buttons);
    execDialog(dialog);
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
