#include "ProductEditDialog.h"

#include "DialogUtils.h"
#include "ExpansionButton.h"
#include "ImageLightbox.h"
#include "MediaImages.h"
#include "ProductCategoryPaths.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {
struct Nutrient {
    const char *key;
    const char *label;
};

constexpr std::array nutrients{
    Nutrient{"energy_kcal", "Energie (kcal)"},
    Nutrient{"fat", "Fett (g)"},
    Nutrient{"saturated_fat", "Gesättigte Fettsäuren (g)"},
    Nutrient{"carbohydrates", "Kohlenhydrate (g)"},
    Nutrient{"sugars", "Zucker (g)"},
    Nutrient{"protein", "Eiweiß (g)"},
    Nutrient{"salt", "Salz (g)"},
    Nutrient{"fiber", "Ballaststoffe (g, optional)"}
};

bool validGtin(const QString &gtin) {
    static const QRegularExpression pattern(R"(\A(?:[0-9]{8}|[0-9]{12,14})\z)");
    return pattern.match(gtin).hasMatch();
}

QLocale numberLocale() {
    auto locale = germanUiLocale();
    locale.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
    return locale;
}

QString numberText(const QJsonValue &value) {
    return value.isDouble() ? numberLocale().toString(value.toDouble(), 'g', QLocale::FloatingPointShortest)
                            : QString();
}

class ProductEditDialog final : public QDialog {
public:
    ProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductImportPreview value,
                      const std::vector<ProductCategory> &categories);

    void reject() override {
        if (!saving) {
            QDialog::reject();
        }
    }

private:
    void addImageField(QFormLayout &form, const QUrl &importImage);
    void addNutrition(QVBoxLayout &layout, const QJsonObject &nutrition, const QString &quantity);
    void showImage(const QPixmap &pixmap, const QString &description);
    void setSaving(bool value);
    void showError(const QString &message);
    bool readNumber(QLineEdit *field, const QString &label, bool required, QJsonValue &value);
    void save();
    void saveProduct(QJsonObject nutrition);

    ApiClient &apiClient;
    Product product;
    QScrollArea *scroll;
    QWidget *formContents;
    QDialogButtonBox *buttons;
    QLabel *status;
    QLineEdit *name;
    QLineEdit *brand;
    QLineEdit *gtin;
    QLineEdit *price;
    QComboBox *category;
    QComboBox *rating;
    QPlainTextEdit *ratingReason;
    ExpansionButton *nutritionToggle;
    QCheckBox *includeNutrition;
    QComboBox *referenceUnit;
    std::array<QLineEdit *, nutrients.size()> nutrientFields;
    MediaImage *imagePreview;
    QLabel *imageDescription;
    QPushButton *clearImage;
    QImage pendingImage;
    int imageRequest = 0;
    bool imageLoading = false;
    bool saving = false;
};

ProductEditDialog::ProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductImportPreview value,
                                     const std::vector<ProductCategory> &categories)
    : QDialog(parent), apiClient(apiClient), product(std::move(value.product)) {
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
    gtin = textField("GTIN", product.gtin);
    gtin->setReadOnly(product.id != 0);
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
    price = textField("Referenzpreis", product.price ? numberText(*product.price) : QString());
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

    addImageField(*form, value.imageUrl);
    addNutrition(*contentLayout, value.nutrition, value.quantity);
    contentLayout->addStretch();
    prepareFormDialog(*this, *buttons);
    name->setFocus();
}

void ProductEditDialog::addImageField(QFormLayout &form, const QUrl &importImage) {
    auto *imageRow = new QWidget(formContents);
    auto *layout = new QHBoxLayout(imageRow);
    layout->setContentsMargins(0, 0, 0, 0);
    imagePreview = new MediaImage(imageRow, Qt::KeepAspectRatio);
    imagePreview->setFixedSize(112, 80);
    imagePreview->setAccessibleName("Produktbild vergrößern");
    imagePreview->enableExpandHover();
    connect(imagePreview, &MediaImage::clicked, this, [this] {
        if (product.imageId) {
            showMediaAssetImage(this, apiClient, product.imageId);
        } else if (!pendingImage.isNull()) {
            ImageLightbox lightbox(*this);
            lightbox.setPixmap(QPixmap::fromImage(pendingImage));
            lightbox.exec();
        }
    });
    layout->addWidget(imagePreview);
    auto *options = new QVBoxLayout;
    imageDescription = new QLabel(imageRow);
    options->addWidget(imageDescription);
    auto *actions = new QHBoxLayout;
    auto *choose = new QPushButton(Icons::get(Icons::Images), "Bild wählen …", imageRow);
    clearImage = new QPushButton("Bild entfernen", imageRow);
    choose->setAutoDefault(false);
    clearImage->setAutoDefault(false);
    actions->addWidget(choose);
    actions->addWidget(clearImage);
    actions->addStretch();
    options->addLayout(actions);
    layout->addLayout(options, 1);
    form.addRow("Produktbild", imageRow);

    connect(choose, &QPushButton::clicked, this, [this] {
        const QString path = showOpenFileDialog(this, "Produktbild auswählen", {},
                                                "Bilder (*.png *.jpg *.jpeg *.webp *.bmp)");
        if (path.isEmpty()) {
            return;
        }
        QImageReader reader(path);
        reader.setAutoTransform(true);
        auto image = reader.read();
        if (image.isNull()) {
            showError("Das ausgewählte Bild konnte nicht gelesen werden.");
            return;
        }
        ++imageRequest;
        imageLoading = false;
        product.imageId = 0;
        pendingImage = std::move(image);
        status->hide();
        showImage(QPixmap::fromImage(pendingImage), "Ausgewähltes Bild");
    });
    connect(clearImage, &QPushButton::clicked, this, [this] {
        ++imageRequest;
        imageLoading = false;
        product.imageId = 0;
        pendingImage = {};
        showImage({}, "Kein Bild");
    });

    if (product.imageId) {
        showImage({}, "Gespeichertes Bild");
        const int request = ++imageRequest;
        apiClient.getMediaThumbnail(product.imageId, *this, [this, request](const QPixmap &preview) {
            if (request == imageRequest) {
                showImage(preview, "Gespeichertes Bild");
            }
        });
    } else if (!importImage.isEmpty()) {
        imageLoading = true;
        showImage({}, "Importbild wird geladen …");
        const int request = ++imageRequest;
        apiClient.getProductImage(importImage, *this, [this, request](QImage image) {
            if (request != imageRequest) {
                return;
            }
            imageLoading = false;
            pendingImage = std::move(image);
            showImage(QPixmap::fromImage(pendingImage), pendingImage.isNull()
                ? "Importbild konnte nicht geladen werden" : "Bild von Open Food Facts");
        });
    } else {
        showImage({}, "Kein Bild");
    }
}

void ProductEditDialog::addNutrition(QVBoxLayout &layout, const QJsonObject &nutrition, const QString &quantity) {
    const bool existing = product.id && !nutrition.isEmpty();
    auto *header = new QHBoxLayout;
    nutritionToggle = new ExpansionButton("Nährwerte", !nutrition.isEmpty(), formContents);
    auto *title = new QLabel("Nährwerte", formContents);
    title->setProperty("formLabel", true);
    header->addWidget(nutritionToggle);
    header->addWidget(title, 1);
    layout.addLayout(header);

    auto *section = new QWidget(formContents);
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    includeNutrition = new QCheckBox("Nährwerte speichern", section);
    includeNutrition->setChecked(existing);
    includeNutrition->setVisible(!existing);
    sectionLayout->addWidget(includeNutrition);
    if (!quantity.isEmpty()) {
        auto *quantityLabel = new QLabel("Packungsgröße laut Open Food Facts: " + quantity, section);
        quantityLabel->setTextFormat(Qt::PlainText);
        quantityLabel->setWordWrap(true);
        sectionLayout->addWidget(quantityLabel);
    }

    auto *fields = new QWidget(section);
    auto *form = new QFormLayout(fields);
    form->setContentsMargins(0, 0, 0, 0);
    referenceUnit = new QComboBox(fields);
    referenceUnit->addItem("Bitte auswählen");
    referenceUnit->addItem("100 g", "100g");
    referenceUnit->addItem("100 ml", "100ml");
    referenceUnit->setCurrentIndex(qMax(0, referenceUnit->findData(nutrition.value("reference_unit").toString())));
    form->addRow("Bezugsmenge", referenceUnit);
    for (std::size_t i = 0; i < nutrients.size(); ++i) {
        auto *field = new QLineEdit(numberText(nutrition.value(nutrients[i].key)), fields);
        field->setClearButtonEnabled(true);
        nutrientFields[i] = field;
        form->addRow(QString::fromUtf8(nutrients[i].label), field);
    }
    fields->setEnabled(existing);
    sectionLayout->addWidget(fields);
    layout.addWidget(section);
    section->setVisible(nutritionToggle->isChecked());
    connect(nutritionToggle, &QToolButton::toggled, section, &QWidget::setVisible);
    connect(includeNutrition, &QCheckBox::toggled, fields, &QWidget::setEnabled);
}

void ProductEditDialog::showImage(const QPixmap &pixmap, const QString &description) {
    imagePreview->setPixmap(pixmap);
    imagePreview->setVisible(!pixmap.isNull());
    imageDescription->setText(description);
    clearImage->setEnabled(product.imageId || !pendingImage.isNull() || imageLoading);
    buttons->button(QDialogButtonBox::Save)->setEnabled(!saving && !imageLoading);
}

void ProductEditDialog::setSaving(const bool value) {
    saving = value;
    formContents->setEnabled(!value);
    buttons->button(QDialogButtonBox::Cancel)->setEnabled(!value);
    buttons->button(QDialogButtonBox::Save)->setEnabled(!value && !imageLoading);
}

void ProductEditDialog::showError(const QString &message) {
    status->setText(message);
    status->show();
}

bool ProductEditDialog::readNumber(QLineEdit *field, const QString &label, const bool required, QJsonValue &value) {
    const QString text = field->text().trimmed();
    if (text.isEmpty() && !required) {
        value = QJsonValue::Null;
        return true;
    }
    bool valid = false;
    const double number = numberLocale().toDouble(text, &valid);
    if (!valid || !std::isfinite(number)) {
        showError(QString("Bitte einen gültigen Wert für „%1“ eingeben.").arg(label));
        if (field != price) {
            nutritionToggle->setChecked(true);
        }
        field->setFocus();
        scroll->ensureWidgetVisible(field);
        return false;
    }
    value = number;
    return true;
}

void ProductEditDialog::save() {
    if (saving || imageLoading) {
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
    if (!product.id) {
        product.gtin = gtin->text().trimmed();
    }
    if (!product.gtin.isEmpty() && !validGtin(product.gtin)) {
        showError("Die GTIN muss aus 8, 12, 13 oder 14 Ziffern bestehen.");
        gtin->setFocus();
        scroll->ensureWidgetVisible(gtin);
        return;
    }
    QJsonValue priceValue;
    if (!readNumber(price, "Referenzpreis", false, priceValue)) {
        return;
    }
    product.price = priceValue.isDouble() ? std::optional(priceValue.toDouble()) : std::nullopt;
    product.brand = brand->text().trimmed();
    product.categoryId = category->currentData().toInt();
    product.rating = rating->currentData().toInt();
    product.ratingReason = ratingReason->toPlainText();

    QJsonObject nutrition;
    if (includeNutrition->isChecked()) {
        const QString unit = referenceUnit->currentData().toString();
        if (unit.isEmpty()) {
            showError("Bitte eine Bezugsmenge für die Nährwerte auswählen.");
            nutritionToggle->setChecked(true);
            referenceUnit->setFocus();
            scroll->ensureWidgetVisible(referenceUnit);
            return;
        }
        nutrition.insert("reference_unit", unit);
        for (std::size_t i = 0; i < nutrients.size(); ++i) {
            QJsonValue value;
            if (!readNumber(nutrientFields[i], QString::fromUtf8(nutrients[i].label),
                            i != nutrients.size() - 1, value)) {
                return;
            }
            nutrition.insert(nutrients[i].key, value);
        }
    }

    setSaving(true);
    if (pendingImage.isNull()) {
        saveProduct(std::move(nutrition));
        return;
    }
    apiClient.uploadProductImage(pendingImage, *this, [this, nutrition = std::move(nutrition)](const int id) {
        if (!id) {
            setSaving(false);
            showError("Das Produktbild konnte nicht gespeichert werden.");
            return;
        }
        product.imageId = id;
        const auto pixmap = QPixmap::fromImage(pendingImage);
        pendingImage = {};
        showImage(pixmap, "Gespeichertes Bild");
        saveProduct(nutrition);
    });
}

void ProductEditDialog::saveProduct(QJsonObject nutrition) {
    apiClient.saveProduct(product, nutrition, *this, [this](const int code) {
        if (code == 201 || code == 204) {
            accept();
            return;
        }
        setSaving(false);
        showError(code == 409 ? "Ein Produkt mit dieser GTIN ist bereits vorhanden."
                               : "Das Produkt konnte nicht gespeichert werden.");
    });
}
}

std::optional<ProductImportPreview> showProductLookupDialog(QWidget *parent, ApiClient &apiClient) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Produkt per GTIN abrufen");
    auto *layout = new QFormLayout(&dialog);
    auto *gtin = new QLineEdit(&dialog);
    gtin->setClearButtonEnabled(true);
    layout->addRow("GTIN", gtin);
    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addRow(status);
    auto *buttons = new QDialogButtonBox(&dialog);
    auto *lookup = buttons->addButton("Abrufen", QDialogButtonBox::AcceptRole);
    auto *manual = buttons->addButton("Manuell erstellen", QDialogButtonBox::ActionRole);
    buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
    prepareFormDialog(dialog, *buttons);

    std::optional<ProductImportPreview> result;
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(manual, &QPushButton::clicked, &dialog, [&] {
        result.emplace();
        const QString code = gtin->text().trimmed();
        if (validGtin(code)) {
            result->product.gtin = code;
        }
        dialog.accept();
    });
    QObject::connect(lookup, &QPushButton::clicked, &dialog, [&] {
        const QString code = gtin->text().trimmed();
        status->show();
        if (!validGtin(code)) {
            status->setText("Bitte eine GTIN mit 8, 12, 13 oder 14 Ziffern eingeben.");
            return;
        }
        status->setText("Produktdaten werden abgerufen …");
        lookup->setEnabled(false);
        manual->setEnabled(false);
        gtin->setEnabled(false);
        apiClient.lookupProduct(code, dialog, [&](const int httpStatus, ProductImportPreview preview) {
            if (httpStatus == 200) {
                result = std::move(preview);
                dialog.accept();
                return;
            }
            status->setText(httpStatus == 404 ? "Zu dieser GTIN wurde kein Produkt gefunden."
                                              : "Die Produktdaten konnten nicht abgerufen werden.");
            lookup->setEnabled(true);
            manual->setEnabled(true);
            gtin->setEnabled(true);
            gtin->setFocus();
        });
    });
    lookup->setDefault(true);
    gtin->setFocus();
    return execDialog(dialog) == QDialog::Accepted ? std::move(result) : std::nullopt;
}

bool showProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductImportPreview value,
                           const std::vector<ProductCategory> &categories) {
    ProductEditDialog dialog(parent, apiClient, std::move(value), categories);
    return execDialog(dialog) == QDialog::Accepted;
}
