#include "ProductEditDialog.h"

#include "DialogUtils.h"
#include "ProductCategoryPaths.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
class ProductEditDialog final : public QDialog {
public:
    ProductEditDialog(QWidget *parent, ApiClient &apiClient, Product product,
                      const std::vector<ProductCategory> &categories);

    void reject() override {
        if (!saving) {
            QDialog::reject();
        }
    }

private:
    void setSaving(bool value);
    void showError(const QString &message);
    void save();

    ApiClient &apiClient;
    Product product;
    QScrollArea *scroll;
    QWidget *formContents;
    QDialogButtonBox *buttons;
    QLabel *status;
    QLineEdit *name;
    QLineEdit *brand;
    QComboBox *category;
    QComboBox *rating;
    QPlainTextEdit *ratingReason;
    bool saving = false;
};

ProductEditDialog::ProductEditDialog(QWidget *parent, ApiClient &apiClient, Product initial,
                                     const std::vector<ProductCategory> &categories)
    : QDialog(parent), apiClient(apiClient), product(std::move(initial)) {
    setWindowTitle(product.id ? "Produkt bearbeiten" : "Produkt erstellen");
    resize(570, 625);
    auto *layout = new QVBoxLayout(this);
    scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);
    formContents = new QWidget(scroll);
    scroll->setWidget(formContents);
    auto *contentLayout = new QVBoxLayout(formContents);
    auto *form = new QFormLayout;
    contentLayout->addLayout(form);

    const auto textField = [this, form](const QString &label, const QString &initial) {
        auto *field = new QLineEdit(initial, formContents);
        field->setClearButtonEnabled(true);
        form->addRow(label, field);
        return field;
    };

    name = textField("Produktname", product.name);
    brand = textField("Marke", product.brand);
    category = new QComboBox(formContents);
    category->addItem("Keine Kategorie", 0);
    const auto paths = productCategoryPaths(categories);
    std::vector<std::pair<QString, int>> options;
    for (const auto &item : categories) {
        options.emplace_back(paths.value(item.id), item.id);
    }
    std::sort(options.begin(), options.end());
    for (const auto &[path, id] : options) {
        category->addItem(path, id);
    }
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    category->setMinimumContentsLength(16);
    category->setCurrentIndex(qMax(0, category->findData(product.categoryId)));
    form->addRow("Kategorie", category);

    rating = new QComboBox(formContents);
    rating->addItem("Keine Bewertung", 0);
    for (int score = 1; score <= 5; ++score) {
        rating->addItem(QString::number(score), score);
    }
    rating->setCurrentIndex(qMax(0, rating->findData(product.rating)));
    form->addRow("Bewertung", rating);
    ratingReason = new QPlainTextEdit(product.ratingReason, formContents);
    ratingReason->setFixedHeight(72);
    form->addRow("Bewertungskommentar", ratingReason);

    status = new QLabel(this);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setText(product.id ? "Speichern" : "Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, this, &ProductEditDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &ProductEditDialog::reject);

    contentLayout->addStretch();
    prepareFormDialog(*this, *buttons);
    name->setFocus();
}

void ProductEditDialog::setSaving(const bool value) {
    saving = value;
    formContents->setEnabled(!value);
    buttons->button(QDialogButtonBox::Cancel)->setEnabled(!value);
    buttons->button(QDialogButtonBox::Save)->setEnabled(!value);
}

void ProductEditDialog::showError(const QString &message) {
    status->setText(message);
    status->show();
}

void ProductEditDialog::save() {
    if (saving) {
        return;
    }
    status->hide();
    product.name = name->text().trimmed();
    if (product.name.isEmpty()) {
        showError("Bitte einen Produktnamen eingeben.");
        name->setFocus();
        scroll->ensureWidgetVisible(name);
        return;
    }

    product.brand = brand->text().trimmed();
    product.categoryId = category->currentData().toInt();
    product.rating = rating->currentData().toInt();
    product.ratingReason = ratingReason->toPlainText();
    setSaving(true);

    apiClient.saveProduct(product, *this, [this](const int code) {
        if (code == 201 || code == 204) {
            accept();
            return;
        }
        setSaving(false);
        showError("Das Produkt konnte nicht gespeichert werden.");
    });
}
}

bool showProductEditDialog(QWidget *parent, ApiClient &apiClient, Product product,
                           const std::vector<ProductCategory> &categories) {
    ProductEditDialog dialog(parent, apiClient, std::move(product), categories);
    return execDialog(dialog) == QDialog::Accepted;
}
