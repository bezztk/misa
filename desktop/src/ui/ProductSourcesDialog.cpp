#include "ProductSourcesDialog.h"

#include "DialogUtils.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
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

class ProductSourcesDialog final : public QDialog {
public:
    ProductSourcesDialog(QWidget *parent, ApiClient &apiClient, int id, std::vector<ProductSource> entries);

    void reject() override {
        if (!saving) {
            QDialog::reject();
        }
    }

private:
    void renderSources(int selectedRow);
    void editSource(int row);
    void save();

    ApiClient &apiClient;
    int productId;
    const std::vector<ProductSource> initialSources;
    std::vector<ProductSource> sources;
    QListWidget *sourceList;
    QWidget *editor;
    QLabel *status;
    QDialogButtonBox *buttons;
    bool saving = false;
};

ProductSourcesDialog::ProductSourcesDialog(QWidget *parent, ApiClient &apiClient, const int id,
                                           std::vector<ProductSource> entries)
    : QDialog(parent), apiClient(apiClient), productId(id), initialSources(std::move(entries)), sources(initialSources) {
    setWindowTitle("Bezugsquellen bearbeiten");
    resize(520, 360);
    auto *layout = new QVBoxLayout(this);
    editor = new QWidget(this);
    layout->addWidget(editor, 1);
    auto *editorLayout = new QVBoxLayout(editor);
    editorLayout->setContentsMargins(0, 0, 0, 0);

    sourceList = new QListWidget(editor);
    sourceList->setAccessibleName("Bezugsquellen");
    sourceList->setStyleSheet(Theme::style(Theme::flatList));
    sourceList->setTextElideMode(Qt::ElideMiddle);
    editorLayout->addWidget(sourceList, 1);

    auto *actions = new QHBoxLayout;
    editorLayout->addLayout(actions);
    auto *add = new QPushButton(Icons::get(Icons::Add), "Hinzufügen …", editor);
    auto *edit = new QPushButton(Icons::get(Icons::Edit), "Bearbeiten …", editor);
    auto *remove = new QPushButton(Icons::get(Icons::Delete), "Löschen", editor);
    for (auto *action : {add, edit, remove}) {
        action->setAutoDefault(false);
        actions->addWidget(action);
    }
    actions->addStretch();
    const auto updateActions = [edit, remove](int row) {
        edit->setEnabled(row >= 0);
        remove->setEnabled(row >= 0);
    };
    connect(sourceList, &QListWidget::currentRowChanged, this, updateActions);
    connect(sourceList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        editSource(sourceList->row(item));
    });
    connect(add, &QPushButton::clicked, this, [this] { editSource(-1); });
    connect(edit, &QPushButton::clicked, this, [this] { editSource(sourceList->currentRow()); });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = sourceList->currentRow();
        sources.erase(sources.begin() + row);
        renderSources(row);
    });

    status = new QLabel(this);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);

    buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, this, &ProductSourcesDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &ProductSourcesDialog::reject);
    prepareFormDialog(*this, *buttons);

    renderSources(0);
    updateActions(sourceList->currentRow());
    if (sources.empty()) {
        add->setFocus();
    } else {
        sourceList->setFocus();
    }
}

void ProductSourcesDialog::renderSources(const int selectedRow) {
    sourceList->clear();
    for (const auto &source : sources) {
        QString label = source.name.isEmpty() ? source.url : source.name;
        if (!source.price.isEmpty()) {
            label += " · " + euroPrice(source.price);
        }
        auto *item = new QListWidgetItem(label, sourceList);
        item->setToolTip(source.url.toHtmlEscaped());
    }
    sourceList->setCurrentRow(qMin(selectedRow, sourceList->count() - 1));
    buttons->button(QDialogButtonBox::Save)->setEnabled(sources != initialSources);
}

void ProductSourcesDialog::editSource(const int row) {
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

void ProductSourcesDialog::save() {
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

    saving = true;
    editor->setEnabled(false);
    buttons->setEnabled(false);
    status->hide();
    apiClient.saveProductSources(productId, changes, removed, *this, [this](const int code) {
        if (code == 204) {
            accept();
            return;
        }
        saving = false;
        editor->setEnabled(true);
        buttons->setEnabled(true);
        status->setText(code == 409 ? "Eine Bezugsquelle wurde inzwischen entfernt. Bitte den Dialog erneut öffnen."
                                    : "Die Bezugsquellen konnten nicht gespeichert werden.");
        status->show();
    });
}
}

bool showProductSourcesDialog(QWidget *parent, ApiClient &apiClient, const int productId,
                              std::vector<ProductSource> sources) {
    ProductSourcesDialog dialog(parent, apiClient, productId, std::move(sources));
    return execDialog(dialog) == QDialog::Accepted;
}
