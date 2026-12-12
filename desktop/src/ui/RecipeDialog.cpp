#include "RecipeDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

#include <limits>
#include <utility>

namespace {
std::optional<int> pickRecipeImage(QWidget *parent, ApiClient &apiClient) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Rezeptbild aus der Galerie auswählen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *searchRow = new QHBoxLayout;
    layout->addLayout(searchRow);
    auto *search = addSearchField(*searchRow, "Galeriebilder suchen");
    auto *status = new QLabel(&dialog);
    layout->addWidget(status);

    auto *images = new QListWidget(&dialog);
    images->setAccessibleName("Galeriebilder");
    images->setTextElideMode(Qt::ElideRight);
    images->setStyleSheet(Theme::style(Theme::flatList));
    auto *preview = new MediaImage(&dialog, Qt::KeepAspectRatio);
    preview->setFixedSize(160, 140);
    preview->setTransparentBackground();
    preview->setEnabled(false);
    auto *results = new QHBoxLayout;
    results->addWidget(images, 1);
    results->addWidget(preview, 0, Qt::AlignTop);
    layout->addLayout(results, 1);
    auto *more = new QPushButton("Weitere Bilder laden", &dialog);
    layout->addWidget(more, 0, Qt::AlignLeft);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *select = buttons->button(QDialogButtonBox::Ok);
    select->setText("Auswählen");
    select->setEnabled(false);
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");

    const auto selectedId = [images] {
        const auto *item = images->currentItem();
        return item ? item->data(Qt::UserRole).toInt() : 0;
    };
    QObject::connect(images, &QListWidget::currentItemChanged, &dialog, [&] {
        const int id = selectedId();
        select->setEnabled(id != 0);
        preview->setPixmap({});
        if (id) {
            apiClient.getMediaThumbnail(id, dialog, [preview, selectedId, id](const QPixmap &pixmap) {
                if (id == selectedId()) preview->setPixmap(pixmap);
            });
        }
    });

    int nextPage = 0;
    quint64 requestId = 0;
    const auto load = [&](const int before) {
        if (!before) images->clear();
        more->hide();
        status->setText("Galeriebilder werden geladen …");
        status->show();
        apiClient.getMediaAssets(MediaAssetFilter::All, 0, before, dialog,
            [&, request = ++requestId, before](auto page) {
                if (request != requestId) return;
                nextPage = page ? page->next : before;
                more->setVisible(nextPage != 0);
                if (!page) {
                    status->setText("Galeriebilder konnten nicht geladen werden.");
                    return;
                }
                for (const auto &asset : page->assets) {
                    if (asset.isVideo()) continue;
                    auto *item = new QListWidgetItem(asset.displayName(), images);
                    item->setData(Qt::UserRole, asset.id);
                    item->setToolTip(asset.displayName());
                }
                status->setVisible(images->count() == 0);
                status->setText(nextPage ? "Auf dieser Seite sind keine Bilder vorhanden." : "Keine Bilder gefunden.");
            }, search->text().trimmed());
    };
    QObject::connect(search, &QLineEdit::textChanged, &dialog, [&] { load(0); });
    QObject::connect(more, &QPushButton::clicked, &dialog, [&] { load(nextPage); });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(images, &QListWidget::itemActivated, &dialog, &QDialog::accept);

    layout->addWidget(buttons);
    prepareFormDialog(dialog, *buttons, 520);
    dialog.resize(560, 420);
    load(0);
    if (execDialog(dialog) != QDialog::Accepted) return std::nullopt;
    return selectedId();
}

std::optional<RecipeIngredient> editIngredient(
    QWidget *parent, ApiClient &apiClient, const RecipeIngredient *ingredient = nullptr
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(ingredient ? "Zutat bearbeiten" : "Zutat hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    QComboBox *foods = nullptr;
    QLineEdit *search = nullptr;
    if (ingredient) {
        auto *label = new QLabel(ingredient->name, &dialog);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        form->addRow("Lebensmittel", label);
    } else {
        auto *searchRow = new QHBoxLayout;
        search = addSearchField(*searchRow, "BLS-Lebensmittel suchen");
        form->addRow(searchRow);
        auto *foodRow = new QHBoxLayout;
        foods = addFilterComboBox(*foodRow, "Lebensmittel");
        foods->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        foodRow->setStretch(0, 1);
        form->addRow("Lebensmittel", foodRow);
    }

    auto *weight = new QDoubleSpinBox(&dialog);
    weight->setLocale(germanUiLocale());
    weight->setDecimals(3);
    weight->setRange(0.001, 999'999'999.999);
    weight->setSingleStep(1);
    weight->setSuffix(" g");
    weight->setValue(ingredient ? ingredient->weightGrams : 100);
    form->addRow("Gewicht", weight);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(ingredient ? "Übernehmen" : "Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);
    const auto updateConfirm = [=] {
        confirm->setEnabled(weight->hasAcceptableInput() && (!foods || foods->currentIndex() >= 0));
    };
    QObject::connect(weight, &QDoubleSpinBox::textChanged, &dialog, updateConfirm);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    quint64 requestId = 0;
    if (foods) {
        const auto load = [&, foods, search] {
            foods->clear();
            foods->setEnabled(false);
            foods->setPlaceholderText("Lebensmittel werden geladen …");
            apiClient.getFoods(search->text().trimmed(), dialog,
                [&requestId, request = ++requestId, foods](auto results) {
                    if (request != requestId) return;
                    if (!results || results->empty()) {
                        foods->setPlaceholderText(results ? "Keine Lebensmittel gefunden"
                                                          : "Lebensmittel konnten nicht geladen werden");
                        return;
                    }
                    const QSignalBlocker blocker(foods);
                    for (const auto &food : *results) foods->addItem(food.name, food.id);
                    foods->setPlaceholderText("Lebensmittel auswählen");
                    foods->setCurrentIndex(-1);
                    foods->setEnabled(true);
                });
            updateConfirm();
        };
        QObject::connect(search, &QLineEdit::textChanged, &dialog, load);
        QObject::connect(foods, &QComboBox::currentIndexChanged, &dialog, updateConfirm);
        search->setFocus();
        load();
    }
    updateConfirm();
    prepareFormDialog(dialog, *buttons, 520);
    if (execDialog(dialog) != QDialog::Accepted) return std::nullopt;
    return RecipeIngredient{
        ingredient ? ingredient->blsFoodId : foods->currentData().toInt(),
        ingredient ? ingredient->name : foods->currentText(),
        weight->value(),
    };
}

class RecipeDialog final : public QDialog {
public:
    RecipeDialog(QWidget *parent, ApiClient &apiClient, RecipeDetails details);
    std::optional<int> savedId;
    void reject() override {
        if (!saving) QDialog::reject();
    }

private:
    void refreshImage();
    void refreshIngredients(int current = -1);
    void save();

    ApiClient &apiClient;
    RecipeDetails details;
    QLineEdit *name;
    QSpinBox *servings;
    MediaImage *image;
    QPushButton *removeImage;
    QListWidget *ingredients;
    QLabel *status;
    bool saving = false;
};

RecipeDialog::RecipeDialog(QWidget *parent, ApiClient &apiClient, RecipeDetails details)
    : QDialog(parent), apiClient(apiClient), details(std::move(details)) {
    setWindowTitle(this->details.recipe.id ? "Rezept bearbeiten" : "Rezept erstellen");
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    name = new QLineEdit(this->details.recipe.name, this);
    name->setMaxLength(150);
    form->addRow("Name", name);
    servings = new QSpinBox(this);
    servings->setLocale(germanUiLocale());
    servings->setRange(1, std::numeric_limits<int>::max());
    servings->setValue(this->details.recipe.servings);
    form->addRow("Portionen", servings);

    auto *imageRow = new QHBoxLayout;
    image = new MediaImage(this, Qt::KeepAspectRatio);
    image->setFixedSize(96, 64);
    image->setTransparentBackground();
    image->setEnabled(false);
    imageRow->addWidget(image);
    auto *chooseImage = new QPushButton("Aus Galerie auswählen …", this);
    imageRow->addWidget(chooseImage);
    removeImage = new QPushButton("Zuordnung entfernen", this);
    imageRow->addWidget(removeImage);
    imageRow->addStretch();
    form->addRow("Rezeptbild", imageRow);
    connect(chooseImage, &QPushButton::clicked, this, [this] {
        if (const auto id = pickRecipeImage(this, this->apiClient)) {
            this->details.recipe.mediaAssetId = *id;
            refreshImage();
        }
    });
    connect(removeImage, &QPushButton::clicked, this, [this] {
        this->details.recipe.mediaAssetId = 0;
        refreshImage();
    });
    refreshImage();

    auto *ingredientHeading = new QLabel("Zutaten", this);
    layout->addWidget(ingredientHeading);
    ingredients = new QListWidget(this);
    ingredientHeading->setBuddy(ingredients);
    ingredients->setAccessibleName("Rezeptzutaten");
    ingredients->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(ingredients, 1);
    auto *actions = new QHBoxLayout;
    auto *add = new QPushButton(Icons::get(Icons::Add), "Zutat hinzufügen", this);
    auto *edit = new QPushButton(Icons::get(Icons::Edit), "Gewicht bearbeiten", this);
    auto *remove = new QPushButton(Icons::get(Icons::Delete), "Zutat entfernen", this);
    actions->addWidget(add);
    actions->addWidget(edit);
    actions->addWidget(remove);
    actions->addStretch();
    layout->addLayout(actions);
    connect(add, &QPushButton::clicked, this, [this] {
        if (auto ingredient = editIngredient(this, this->apiClient)) {
            this->details.ingredients.push_back(std::move(*ingredient));
            refreshIngredients(static_cast<int>(this->details.ingredients.size() - 1));
        }
    });
    const auto editWeight = [this] {
        const int row = ingredients->currentRow();
        if (row < 0) return;
        auto &ingredient = this->details.ingredients[row];
        if (auto changed = editIngredient(this, this->apiClient, &ingredient)) {
            ingredient.weightGrams = changed->weightGrams;
            refreshIngredients(row);
        }
    };
    connect(edit, &QPushButton::clicked, this, editWeight);
    connect(ingredients, &QListWidget::itemActivated, this, editWeight);
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = ingredients->currentRow();
        if (row < 0) return;
        auto &entries = this->details.ingredients;
        entries.erase(entries.begin() + row);
        refreshIngredients(qMin(row, static_cast<int>(entries.size()) - 1));
    });
    const auto updateIngredientActions = [edit, remove](int row) {
        edit->setEnabled(row >= 0);
        remove->setEnabled(row >= 0);
    };
    connect(ingredients, &QListWidget::currentRowChanged, this, updateIngredientActions);
    updateIngredientActions(-1);
    refreshIngredients();

    status = new QLabel(this);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    auto *saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);
    const auto updateSave = [this, saveButton] {
        saveButton->setEnabled(!name->text().trimmed().isEmpty() && servings->hasAcceptableInput());
    };
    connect(name, &QLineEdit::textChanged, this, updateSave);
    connect(servings, &QSpinBox::textChanged, this, updateSave);
    connect(buttons, &QDialogButtonBox::accepted, this, &RecipeDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &RecipeDialog::reject);
    updateSave();
    prepareFormDialog(*this, *buttons, 570);
    name->setFocus();
}

void RecipeDialog::refreshImage() {
    const int id = details.recipe.mediaAssetId;
    image->setPixmap({});
    image->setVisible(id != 0);
    removeImage->setVisible(id != 0);
    if (id) {
        apiClient.getMediaThumbnail(id, *this, [this, id](const QPixmap &pixmap) {
            if (id == details.recipe.mediaAssetId) image->setPixmap(pixmap);
        });
    }
}

void RecipeDialog::refreshIngredients(const int current) {
    ingredients->clear();
    for (const auto &ingredient : details.ingredients) {
        ingredients->addItem(QStringLiteral("%1 · %2 g")
            .arg(ingredient.name, germanUiLocale().toString(ingredient.weightGrams, 'g', 15)));
    }
    ingredients->setCurrentRow(current);
}

void RecipeDialog::save() {
    details.recipe.name = name->text().trimmed();
    details.recipe.servings = servings->value();
    saving = true;
    setEnabled(false);
    status->setText("Rezept wird gespeichert …");
    status->show();
    apiClient.saveRecipe(details.recipe, details.ingredients, *this, [this](const std::optional<int> id) {
        saving = false;
        setEnabled(true);
        if (id) {
            savedId = id;
            accept();
        } else {
            status->setText("Das Rezept konnte nicht gespeichert werden.");
        }
    });
}
}

std::optional<int> showRecipeDialog(QWidget *parent, ApiClient &apiClient, RecipeDetails details) {
    RecipeDialog dialog(parent, apiClient, std::move(details));
    execDialog(dialog);
    return dialog.savedId;
}
