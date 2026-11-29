#include "LiteraryView.h"

#include "../api/ApiClient.h"
#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStringList>
#include <QVBoxLayout>

#include <utility>

namespace {
QString kindName(const LiteraryEntryKind kind) {
    return kind == LiteraryEntryKind::Poem ? "Gedicht" : "Zitat";
}

QLabel *addCardText(QVBoxLayout &layout, const QString &text) {
    auto *label = new QLabel(text, layout.parentWidget());
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    label->setSizePolicy(policy);
    layout.addWidget(label);
    return label;
}

void addCardDetail(QVBoxLayout &layout, const QString &text) {
    addCardText(layout, text)->setStyleSheet(
        Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;")
    );
}

void populateCategoryCombo(QComboBox &combo, const std::vector<LiteraryCategory> &categories,
                           const QString &firstLabel, const int selectedId) {
    const QSignalBlocker blocker(combo);
    combo.clear();
    combo.addItem(firstLabel, 0);
    for (const auto &category : categories) {
        combo.addItem(category.name, category.id);
    }
    combo.setCurrentIndex(qMax(0, combo.findData(selectedId)));
}
}

LiteraryView::LiteraryView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    layout->addLayout(toolbar);
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    search = addSearchField(*toolbar, "Zitate und Gedichte suchen");
    categoryFilter = addFilterComboBox(*toolbar, "Kategorie");
    categoryFilter->addItem("Alle Kategorien", 0);

    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Zitate und Gedichte");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll);

    connect(search, &QLineEdit::textChanged, this, &LiteraryView::renderCards);
    connect(categoryFilter, &QComboBox::currentIndexChanged, this, &LiteraryView::renderCards);
    connect(&apiClient, &ApiClient::literaryEntriesReceived, this,
            [this](const std::vector<LiteraryEntry> &receivedEntries,
                   const std::vector<LiteraryCategory> &receivedCategories) {
                entries = receivedEntries;
                categories = receivedCategories;
                populateCategoryCombo(*categoryFilter, categories, "Alle Kategorien",
                                      categoryFilter->currentData().toInt());
                renderCards();
            });
    connect(&apiClient, &ApiClient::literaryEntriesChanged, this, [this] {
        this->apiClient.getLiteraryEntries();
    });
    apiClient.getLiteraryEntries();
}

void LiteraryView::renderCards() {
    const QString query = search->text().trimmed();
    const int categoryId = categoryFilter->currentData().toInt();
    auto *cards = new QWidget;
    auto *list = new QVBoxLayout(cards);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(0);
    list->setAlignment(Qt::AlignTop);
    for (const auto &entry : entries) {
        if (categoryId != 0 && entry.categoryId != categoryId) {
            continue;
        }
        if (!entry.content.contains(query, Qt::CaseInsensitive)
            && !entry.title.contains(query, Qt::CaseInsensitive)
            && !entry.source.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (list->count() > 0) {
            auto *separator = new QFrame(cards);
            separator->setFixedHeight(Theme::metric("borderWidth"));
            separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
            list->addWidget(separator);
        }

        auto *card = new QWidget(cards);
        auto *cardLayout = new QVBoxLayout(card);
        const int horizontal = Theme::metric("spaceXl");
        const int vertical = Theme::metric("spaceMd");
        cardLayout->setContentsMargins(horizontal, vertical, horizontal, vertical);
        cardLayout->setSpacing(Theme::metric("spaceXs"));
        if (!entry.title.isEmpty()) {
            auto *title = addCardText(*cardLayout, entry.title);
            auto font = title->font();
            font.setPixelSize(Theme::metric("fontTitle"));
            font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
            title->setFont(font);
        }
        addCardText(*cardLayout, entry.content);
        if (!entry.source.isEmpty()) {
            addCardDetail(*cardLayout, QString("Quelle: %1").arg(entry.source));
        }
        QStringList details{
            kindName(entry.kind),
            germanUiLocale().toString(entry.createdAt.date(), QStringLiteral("dd.MM.yyyy"))
        };
        for (const auto &category : categories) {
            if (entry.categoryId == category.id) {
                details.append(category.name);
                break;
            }
        }
        addCardDetail(*cardLayout, details.join(" · "));

        card->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(card, &QWidget::customContextMenuRequested, this, [this, card, entry](const QPoint &position) {
            showEntryMenu(entry, card->mapToGlobal(position));
        });
        list->addWidget(card);
    }
    scroll->setWidget(cards);
    cards->setAutoFillBackground(false);
}

void LiteraryView::showEntryMenu(LiteraryEntry entry, const QPoint &position) {
    QMenu menu(this);
    const auto *edit = menu.addAction(QIcon(":/assets/icons/edit.png"), "Bearbeiten");
    menu.addSeparator();
    const QString label = kindName(entry.kind) + " löschen";
    const auto *remove = menu.addAction(contextMenuDeleteIcon(), label);
    const auto *selected = menu.exec(position);
    if (selected == edit) {
        openEntryDialog(entry);
    } else if (selected == remove && QMessageBox::question(
                   this, label, "Diesen Eintrag löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteLiteraryEntry(entry.id);
    }
}

void LiteraryView::openCreateDialog(const LiteraryEntryKind kind) {
    openEntryDialog({.kind = kind});
}

void LiteraryView::openEntryDialog(LiteraryEntry entry) {
    if (const auto edited = showLiteraryEntryDialog(this, apiClient, std::move(entry), &categories)) {
        apiClient.saveLiteraryEntry(*edited);
    }
}

std::optional<LiteraryEntry> showLiteraryEntryDialog(
    QWidget *parent, ApiClient &apiClient, LiteraryEntry entry,
    const std::vector<LiteraryCategory> *categories
) {
    const bool creating = entry.id == 0;
    QDialog dialog(parent);
    dialog.setWindowTitle(kindName(entry.kind) + (creating ? " erstellen" : " bearbeiten"));
    auto *form = new QFormLayout(&dialog);
    QLineEdit *title = nullptr;
    if (entry.kind == LiteraryEntryKind::Poem) {
        title = new QLineEdit(entry.title, &dialog);
        form->addRow("Titel (optional)", title);
    }
    auto *content = new QPlainTextEdit(entry.content, &dialog);
    content->setMinimumHeight(130);
    form->addRow("Inhalt", content);
    auto *source = new QLineEdit(entry.source, &dialog);
    form->addRow("Quellenangabe (optional)", source);

    auto *categoryEdit = new QComboBox(&dialog);
    categoryEdit->setMinimumHeight(Theme::metric("formFieldHeight"));
    form->addRow("Kategorie", categoryEdit);
    const int selectedCategory = entry.categoryId.value_or(0);
    const auto updateCategories = [categoryEdit](const std::vector<LiteraryCategory> &available) {
        populateCategoryCombo(*categoryEdit, available, "Keine Kategorie", categoryEdit->currentData().toInt());
    };
    if (categories) {
        populateCategoryCombo(*categoryEdit, *categories, "Keine Kategorie", selectedCategory);
    } else {
        categoryEdit->addItem("Keine Kategorie", 0);
        apiClient.getLiteraryCategories(dialog, updateCategories);
    }
    QObject::connect(&apiClient, &ApiClient::literaryEntriesReceived, &dialog,
        [updateCategories](const std::vector<LiteraryEntry> &, const std::vector<LiteraryCategory> &available) {
            updateCategories(available);
        });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Ok);
    save->setText(creating ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [content, save] { save->setEnabled(!content->toPlainText().trimmed().isEmpty()); };
    updateSave();
    QObject::connect(content, &QPlainTextEdit::textChanged, &dialog, updateSave);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    (title ? static_cast<QWidget *>(title) : content)->setFocus();
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    entry.title = title ? title->text() : QString{};
    entry.content = content->toPlainText();
    entry.source = source->text();
    const int categoryId = categoryEdit->currentData().toInt();
    entry.categoryId = categoryId != 0 ? std::optional{categoryId} : std::nullopt;
    return entry;
}

void LiteraryView::openCategoriesDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle("Kategorien verwalten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *list = new QListWidget(&dialog);
    list->setAccessibleName("Kategorien");
    list->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(list);

    auto *actions = new QHBoxLayout;
    auto *add = new QPushButton("Erstellen", &dialog);
    auto *rename = new QPushButton("Umbenennen", &dialog);
    auto *remove = new QPushButton("Löschen", &dialog);
    actions->addWidget(add);
    actions->addWidget(rename);
    actions->addWidget(remove);
    actions->addStretch();
    layout->addLayout(actions);

    const auto populateCategories = [list, rename, remove](const std::vector<LiteraryCategory> &available) {
        list->clear();
        rename->setEnabled(false);
        remove->setEnabled(false);
        for (const auto &category : available) {
            auto *item = new QListWidgetItem(category.name, list);
            item->setData(Qt::UserRole, category.id);
        }
    };
    connect(list, &QListWidget::currentItemChanged, &dialog, [rename, remove](const QListWidgetItem *item) {
        rename->setEnabled(item != nullptr);
        remove->setEnabled(item != nullptr);
    });
    populateCategories(categories);
    connect(&apiClient, &ApiClient::literaryEntriesReceived, &dialog,
            [populateCategories](const std::vector<LiteraryEntry> &,
                                 const std::vector<LiteraryCategory> &available) {
                populateCategories(available);
            });
    connect(add, &QPushButton::clicked, &dialog, [this, &dialog] {
        const auto name = showTextInputDialog(&dialog, "Kategorie erstellen", "Name");
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveLiteraryCategory(0, *name);
        }
    });
    connect(rename, &QPushButton::clicked, &dialog, [this, &dialog, list] {
        const auto *selected = list->currentItem();
        const int id = selected->data(Qt::UserRole).toInt();
        const auto name = showTextInputDialog(&dialog, "Kategorie umbenennen", "Name", "Speichern", selected->text());
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveLiteraryCategory(id, *name);
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, &dialog, list] {
        const auto *selected = list->currentItem();
        const int id = selected->data(Qt::UserRole).toInt();
        if (QMessageBox::question(&dialog, "Kategorie löschen",
                QString("Kategorie „%1“ und ihre Zuordnungen löschen?").arg(selected->text()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            apiClient.deleteLiteraryCategory(id);
        }
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    dialog.exec();
}
