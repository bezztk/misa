#include "ProductEditDialog.h"

#include "DialogUtils.h"
#include "ImageLightbox.h"
#include "MediaImages.h"
#include "ProductCategoryPaths.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace {
std::optional<ProductSource> showSourceEditor(QWidget *parent, ProductSource source, const bool editing) {
    QDialog dialog(parent);
    dialog.setWindowTitle(editing ? "Bezugsquelle bearbeiten" : "Bezugsquelle hinzufügen");
    auto *form = new QFormLayout(&dialog);
    auto *name = new QLineEdit(source.name, &dialog);
    auto *url = new QLineEdit(source.url, &dialog);
    auto *price = new QLineEdit(QString(source.price).replace('.', ','), &dialog);
    form->addRow("Name", name);
    form->addRow("URL", url);
    form->addRow("Preis (€)", price);

    auto *error = new QLabel(&dialog);
    error->setWordWrap(true);
    error->hide();
    form->addRow(error);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(editing ? "Speichern" : "Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [name, url, save] {
        save->setEnabled(!name->text().trimmed().isEmpty() || !url->text().trimmed().isEmpty());
    };
    QObject::connect(name, &QLineEdit::textChanged, &dialog, updateSave);
    QObject::connect(url, &QLineEdit::textChanged, &dialog, updateSave);
    updateSave();
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto address = url->text().trimmed();
        const auto parsedUrl = QUrl::fromUserInput(address);
        if (!address.isEmpty() && (!parsedUrl.isValid() || parsedUrl.host().isEmpty()
            || (parsedUrl.scheme() != "http" && parsedUrl.scheme() != "https"))) {
            error->setText("Bitte eine gültige Webadresse eingeben.");
            error->show();
            url->setFocus();
            return;
        }

        const auto amount = price->text().trimmed();
        static const QRegularExpression decimal(R"(\A-?[0-9]+(?:[.,][0-9]+)?\z)");
        if (!amount.isEmpty() && !decimal.match(amount).hasMatch()) {
            error->setText("Bitte einen gültigen Preis eingeben, etwa 1,49.");
            error->show();
            price->setFocus();
            return;
        }

        source.name = name->text().trimmed();
        source.url = address.isEmpty() ? QString() : parsedUrl.toString(QUrl::FullyEncoded);
        source.price = QString(amount).replace(',', '.');
        dialog.accept();
    });
    prepareFormDialog(dialog, *buttons);
    name->setFocus();
    return execDialog(dialog) == QDialog::Accepted ? std::optional(std::move(source)) : std::nullopt;
}

class ProductEditDialog final : public QDialog {
public:
    ProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductDetails details,
                      const std::vector<ProductCategory> &categories);

    void reject() override {
        if (!saving) {
            QDialog::reject();
        }
    }

private:
    void addImageField(QFormLayout &form);
    void showImage(const QPixmap &pixmap, const QString &description);
    void addSourcesField(QFormLayout &form);
    void renderSources(int selectedRow);
    void editSource(int row);
    void showSourceMenu(const QPoint &position);
    void setSaving(bool value);
    void showError(const QString &message);
    void save();
    void saveProduct();

    ApiClient &apiClient;
    Product product;
    const std::vector<ProductSource> initialSources;
    std::vector<ProductSource> sources;
    QScrollArea *scroll;
    QWidget *formContents;
    QDialogButtonBox *buttons;
    QLabel *status;
    QLineEdit *name;
    QLineEdit *brand;
    QComboBox *category;
    QComboBox *rating;
    QPlainTextEdit *ratingReason;
    QListWidget *sourceList;
    MediaImage *imagePreview;
    QLabel *imageDescription;
    QPushButton *clearImage;
    QImage pendingImage;
    int imageRequest = 0;
    bool saving = false;
};

ProductEditDialog::ProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductDetails details,
                                     const std::vector<ProductCategory> &categories)
    : QDialog(parent), apiClient(apiClient), product(std::move(details.product)),
      initialSources(std::move(details.sources)), sources(initialSources) {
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

    addImageField(*form);
    addSourcesField(*form);
    contentLayout->addStretch();
    prepareFormDialog(*this, *buttons);
    name->setFocus();
}

void ProductEditDialog::addImageField(QFormLayout &form) {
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
        product.imageId = 0;
        pendingImage = std::move(image);
        status->hide();
        showImage(QPixmap::fromImage(pendingImage), "Ausgewähltes Bild");
    });
    connect(clearImage, &QPushButton::clicked, this, [this] {
        ++imageRequest;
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
    } else {
        showImage({}, "Kein Bild");
    }
}

void ProductEditDialog::showImage(const QPixmap &pixmap, const QString &description) {
    imagePreview->setPixmap(pixmap);
    imagePreview->setVisible(!pixmap.isNull());
    imageDescription->setText(description);
    clearImage->setEnabled(product.imageId || !pendingImage.isNull());
}

void ProductEditDialog::addSourcesField(QFormLayout &form) {
    auto *section = new QWidget(formContents);
    auto *layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    sourceList = new QListWidget(section);
    sourceList->setAccessibleName("Bezugsquellen");
    sourceList->setStyleSheet(Theme::style(Theme::flatList));
    sourceList->setTextElideMode(Qt::ElideMiddle);
    sourceList->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(sourceList);

    auto *add = new QPushButton(Icons::get(Icons::Add), "Bezugsquelle hinzufügen …", section);
    add->setAutoDefault(false);
    layout->addWidget(add, 0, Qt::AlignLeft);
    form.addRow("Bezugsquellen", section);
    connect(add, &QPushButton::clicked, this, [this] { editSource(-1); });
    connect(sourceList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        editSource(sourceList->row(item));
    });
    connect(sourceList, &QWidget::customContextMenuRequested, this, &ProductEditDialog::showSourceMenu);
    renderSources(-1);
}

void ProductEditDialog::renderSources(const int selectedRow) {
    sourceList->clear();
    for (const auto &source : sources) {
        QString label = source.name.isEmpty() ? source.url : source.name;
        if (!source.price.isEmpty()) {
            label += " · " + euroPrice(source.price);
        }
        auto *item = new QListWidgetItem(label, sourceList);
        item->setToolTip(source.url.toHtmlEscaped());
    }
    sourceList->setVisible(!sources.empty());
    if (!sources.empty()) {
        const int rows = std::min(sourceList->count(), 4);
        sourceList->setFixedHeight(rows * sourceList->sizeHintForRow(0) + 2 * sourceList->frameWidth());
        sourceList->setCurrentRow(qMin(selectedRow, sourceList->count() - 1));
    }
}

void ProductEditDialog::editSource(const int row) {
    const bool editing = row >= 0;
    auto source = showSourceEditor(this, editing ? sources[row] : ProductSource{}, editing);
    if (!source) {
        return;
    }
    if (editing) {
        sources[row] = std::move(*source);
        renderSources(row);
    } else {
        sources.push_back(std::move(*source));
        renderSources(sourceList->count());
    }
}

void ProductEditDialog::showSourceMenu(const QPoint &position) {
    const auto *item = sourceList->itemAt(position);
    if (!item) {
        return;
    }
    const int row = sourceList->row(item);
    QMenu menu(this);
    if (!sources[row].url.isEmpty()) {
        menu.addAction(Icons::get(Icons::Open), "Im Browser öffnen", this, [this, url = sources[row].url] {
            if (!QDesktopServices::openUrl(QUrl(url))) {
                showError("Die Bezugsquelle konnte nicht im Browser geöffnet werden.");
            }
        });
    }
    menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, row] { editSource(row); });
    menu.addAction(Icons::get(Icons::Delete), "Entfernen", this, [this, row] {
        sources.erase(sources.begin() + row);
        renderSources(row);
    });
    menu.exec(sourceList->viewport()->mapToGlobal(position));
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
    if (pendingImage.isNull()) {
        saveProduct();
        return;
    }
    apiClient.uploadProductImage(pendingImage, *this, [this](const int id) {
        if (!id) {
            setSaving(false);
            showError("Das Produktbild konnte nicht gespeichert werden.");
            return;
        }
        product.imageId = id;
        const auto pixmap = QPixmap::fromImage(pendingImage);
        pendingImage = {};
        showImage(pixmap, "Gespeichertes Bild");
        saveProduct();
    });
}

void ProductEditDialog::saveProduct() {
    std::vector<ProductSource> changes;
    for (const auto &source : sources) {
        if (std::ranges::find(initialSources, source) == initialSources.end()) {
            changes.push_back(source);
        }
    }
    std::vector<int> removed;
    for (const auto &source : initialSources) {
        if (std::ranges::find(sources, source.id, &ProductSource::id) == sources.end()) {
            removed.push_back(source.id);
        }
    }
    apiClient.saveProduct(product, changes, removed, *this, [this](const int code) {
        if (code == 201 || code == 204) {
            accept();
            return;
        }
        setSaving(false);
        showError(code == 409 ? "Eine Bezugsquelle wurde inzwischen entfernt. Bitte das Produkt erneut öffnen."
                               : "Das Produkt konnte nicht gespeichert werden.");
    });
}
}

bool showProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductDetails details,
                           const std::vector<ProductCategory> &categories) {
    ProductEditDialog dialog(parent, apiClient, std::move(details), categories);
    return execDialog(dialog) == QDialog::Accepted;
}
