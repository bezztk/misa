#include "TextCollectionView.h"
#include "resources/Icons.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

QString textEntryKindName(const TextEntryKind kind) {
    switch (kind) {
        case TextEntryKind::Highlight: return "Markierung";
        case TextEntryKind::Quote: return "Zitat";
        case TextEntryKind::Poem: return "Gedicht";
    }
    Q_UNREACHABLE();
}

namespace {
void addTextEntryKinds(QComboBox &combo) {
    for (const auto kind : {TextEntryKind::Highlight, TextEntryKind::Quote, TextEntryKind::Poem}) {
        combo.addItem(textEntryKindName(kind), static_cast<int>(kind));
    }
}

QLabel *entryLabel(QWidget *parent, const int fontSize, const QFont::Weight weight = QFont::Normal) {
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto font = label->font();
    font.setPixelSize(fontSize);
    font.setWeight(weight);
    label->setFont(font);
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    label->setSizePolicy(policy);
    return label;
}

void populateCategoryCombo(QComboBox &combo, const std::vector<TextCategory> &categories,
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

TextCollectionView::TextCollectionView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    layout->addLayout(toolbar);
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, 0);
    toolbar->setSpacing(vertical);
    search = addSearchField(*toolbar, "Texteinträge suchen");
    kindFilter = addFilterComboBox(*toolbar, "Typ");
    kindFilter->addItem("Alle Typen", -1);
    addTextEntryKinds(*kindFilter);
    categoryFilter = addFilterComboBox(*toolbar, "Kategorie");
    categoryFilter->addItem("Alle Kategorien", 0);

    entryCount = new QLabel(this);
    entryCount->setContentsMargins(horizontal, 0, horizontal, 0);
    entryCount->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
    layout->addWidget(entryCount);

    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Textsammlung");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->verticalScrollBar()->setProperty("nativeScrolling", true);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll);

    connect(search, &QLineEdit::textChanged, this, &TextCollectionView::renderCards);
    connect(kindFilter, &QComboBox::currentIndexChanged, this, &TextCollectionView::renderCards);
    connect(categoryFilter, &QComboBox::currentIndexChanged, this, &TextCollectionView::renderCards);
    connect(&apiClient, &ApiClient::textEntriesReceived, this,
            [this](const std::vector<TextEntry> &receivedEntries,
                   const std::vector<TextCategory> &receivedCategories) {
                entries = receivedEntries;
                categories = receivedCategories;
                populateCategoryCombo(*categoryFilter, categories, "Alle Kategorien",
                                      categoryFilter->currentData().toInt());
                renderCards();
            });
    connect(&apiClient, &ApiClient::textEntriesChanged, this, [this] {
        this->apiClient.getTextEntries();
    });
    apiClient.getTextEntries();
}

void TextCollectionView::renderCards() {
    const QString query = search->text().trimmed();
    const int categoryId = categoryFilter->currentData().toInt();
    const int kind = kindFilter->currentData().toInt();
    auto *cards = new QWidget;
    cards->setStyleSheet(Theme::style("QWidget#textEntry:hover { background: ${stateHover}; }"));
    auto *list = new QVBoxLayout(cards);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(0);
    list->setAlignment(Qt::AlignTop);
    const int detailFontSize = Theme::metric("fontCaption");
    const auto detailStyle = Theme::style("color: ${textSecondary};");
    int visibleEntries = 0;
    for (const auto &entry : entries) {
        if ((categoryId != 0 && entry.categoryId != categoryId)
            || (kind != -1 && static_cast<int>(entry.kind) != kind)) {
            continue;
        }
        if (!entry.content.contains(query, Qt::CaseInsensitive)
            && !entry.title.contains(query, Qt::CaseInsensitive)
            && !entry.author.contains(query, Qt::CaseInsensitive)
            && !entry.bookTitle.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (visibleEntries > 0) {
            auto *separator = new QFrame(cards);
            separator->setFixedHeight(Theme::metric("borderWidth"));
            separator->setStyleSheet(Theme::style("background: ${textCollectionDivider};"));
            list->addWidget(separator);
        }

        const auto category = std::ranges::find(categories, entry.categoryId.value_or(0), &TextCategory::id);
        const bool hasCategory = category != categories.end() && !category->name.isEmpty();
        const int columns = hasCategory ? 2 : 1;
        const bool hasTitle = !entry.title.isEmpty();

        auto *card = new QWidget(cards);
        card->setObjectName("textEntry");
        card->setAttribute(Qt::WA_Hover);
        card->setAttribute(Qt::WA_StyledBackground);
        auto *cardLayout = new QGridLayout(card);
        const int horizontal = Theme::metric("spaceXl");
        const int vertical = Theme::metric("spaceLg");
        cardLayout->setContentsMargins(horizontal, vertical, horizontal, vertical);
        cardLayout->setVerticalSpacing(Theme::metric("spaceXs"));
        cardLayout->setHorizontalSpacing(Theme::metric("spaceMd"));
        cardLayout->setColumnStretch(0, 1);

        auto *content = entryLabel(card, 15);
        content->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        content->setTextFormat(Qt::RichText);
        content->setText(QStringLiteral("<p style=\"margin: 0; white-space: pre-wrap; line-height: 135%;\">%1</p>")
                             .arg(entry.content.toHtmlEscaped()));

        auto *firstLine = content;
        if (hasTitle) {
            auto *title = entryLabel(card, 17, Theme::fontWeight("fontWeightEmphasis"));
            title->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            title->setText(entry.title);
            cardLayout->addWidget(title, 0, 0);
            firstLine = title;
        }
        const int contentRow = hasTitle ? 1 : 0;
        cardLayout->addWidget(content, contentRow, 0, 1, hasTitle ? columns : 1);

        if (hasCategory) {
            auto *label = entryLabel(card, detailFontSize);
            label->setText(category->name);
            label->setStyleSheet(detailStyle);
            label->setAlignment(Qt::AlignRight | Qt::AlignTop);
            auto policy = label->sizePolicy();
            policy.setHorizontalPolicy(QSizePolicy::Preferred);
            label->setSizePolicy(policy);
            label->setMaximumWidth(180);
            label->setContentsMargins(0, firstLine->fontMetrics().ascent() - label->fontMetrics().ascent(), 0, 0);
            cardLayout->addWidget(label, 0, 1, Qt::AlignTop);
        }
        auto *details = entryLabel(card, detailFontSize);
        QString detailText = textEntryKindName(entry.kind);
        if (!entry.author.isEmpty()) {
            detailText += " · " + entry.author;
        }
        details->setText(detailText);
        details->setStyleSheet(detailStyle);
        if (entry.kind == TextEntryKind::Quote) {
            auto *detailRow = new QHBoxLayout;
            detailRow->setSpacing(cardLayout->horizontalSpacing());
            details->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            detailRow->addWidget(details, 1);

            auto *date = new QLabel(entry.createdAt.date().toString("dd.MM.yyyy"), card);
            date->setFont(details->font());
            date->setStyleSheet(detailStyle);
            date->setAlignment(Qt::AlignRight | Qt::AlignTop);
            date->setAttribute(Qt::WA_TransparentForMouseEvents);
            detailRow->addWidget(date);
            cardLayout->addLayout(detailRow, contentRow + 1, 0, 1, columns);
        } else {
            cardLayout->addWidget(details, contentRow + 1, 0, 1, columns);
        }

        if (entry.bookId) {
            auto *book = entryLabel(card, detailFontSize);
            book->setStyleSheet(detailStyle);
            if (entry.chapterIndex) {
                book->setAttribute(Qt::WA_TransparentForMouseEvents, false);
                book->setTextFormat(Qt::RichText);
                book->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
                book->setToolTip("Zur Textstelle im Buch");
                book->setText(QStringLiteral("<a href=\"book\">%1</a>").arg(entry.bookTitle.toHtmlEscaped()));
                connect(book, &QLabel::linkActivated, this, [this, entry] {
                    emit bookTextEntryRequested(entry);
                });
            } else {
                book->setText(entry.bookTitle);
            }
            cardLayout->addWidget(book, contentRow + 2, 0, 1, columns);
        }

        card->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(card, &QWidget::customContextMenuRequested, this, [this, card, entry](const QPoint &position) {
            showEntryMenu(entry, card->mapToGlobal(position));
        });
        list->addWidget(card);
        ++visibleEntries;
    }
    entryCount->setText(visibleEntries == 1 ? QStringLiteral("1 Eintrag")
        : QStringLiteral("%1 Einträge").arg(germanUiLocale().toString(visibleEntries)));
    scroll->setWidget(cards);
    cards->setAutoFillBackground(false);
}

void TextCollectionView::showEntryMenu(TextEntry entry, const QPoint &position) {
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    menu.addSeparator();
    const QString label = textEntryKindName(entry.kind) + " löschen";
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), label);
    const auto *selected = menu.exec(position);
    if (selected == edit) {
        openEntryDialog(entry);
    } else if (selected == remove && QMessageBox::question(
                   this, label, "Diesen Eintrag löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteTextEntry(entry.id);
    }
}

void TextCollectionView::openCreateDialog() {
    openEntryDialog({.kind = TextEntryKind::Quote});
}

void TextCollectionView::openEntryDialog(TextEntry entry) {
    if (const auto edited = showTextEntryDialog(this, apiClient, std::move(entry), &categories)) {
        apiClient.saveTextEntry(*edited);
    }
}

std::optional<TextEntry> showTextEntryDialog(
    QWidget *parent, ApiClient &apiClient, TextEntry entry,
    const std::vector<TextCategory> *categories
) {
    const bool creating = entry.id == 0;
    const bool bookEntry = entry.isFromBook();
    QDialog dialog(parent);
    dialog.setWindowTitle(creating ? "Texteintrag erstellen" : "Texteintrag bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *kindEdit = new QComboBox(&dialog);
    kindEdit->setMinimumHeight(Theme::metric("formFieldHeight"));
    addTextEntryKinds(*kindEdit);
    kindEdit->setCurrentIndex(kindEdit->findData(static_cast<int>(entry.kind)));
    form->addRow("Typ", kindEdit);
    auto *title = new QLineEdit(entry.title, &dialog);
    form->addRow("Titel (optional)", title);
    auto *content = new QPlainTextEdit(entry.content, &dialog);
    content->setMinimumHeight(130);
    content->setReadOnly(bookEntry);
    form->addRow("Inhalt", content);
    QLineEdit *author = nullptr;
    if (!bookEntry) {
        author = new QLineEdit(entry.author, &dialog);
        form->addRow("Autor (optional)", author);
    } else if (!entry.author.isEmpty()) {
        auto *bookAuthor = new QLabel(entry.author, &dialog);
        bookAuthor->setTextFormat(Qt::PlainText);
        form->addRow("Autor", bookAuthor);
    }

    auto *categoryEdit = new QComboBox(&dialog);
    categoryEdit->setMinimumHeight(Theme::metric("formFieldHeight"));
    form->addRow("Kategorie", categoryEdit);
    const int selectedCategory = entry.categoryId.value_or(0);
    const auto updateCategories = [categoryEdit](const std::vector<TextCategory> &available) {
        populateCategoryCombo(*categoryEdit, available, "Keine Kategorie", categoryEdit->currentData().toInt());
    };
    if (categories) {
        populateCategoryCombo(*categoryEdit, *categories, "Keine Kategorie", selectedCategory);
    } else {
        categoryEdit->setEnabled(false);
        apiClient.getTextCategories(dialog, [categoryEdit, selectedCategory](const std::vector<TextCategory> &available) {
            populateCategoryCombo(*categoryEdit, available, "Keine Kategorie", selectedCategory);
            categoryEdit->setEnabled(true);
        });
    }
    QObject::connect(&apiClient, &ApiClient::textEntriesReceived, &dialog,
        [updateCategories](const std::vector<TextEntry> &, const std::vector<TextCategory> &available) {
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
    (bookEntry ? static_cast<QWidget *>(kindEdit) : content)->setFocus();
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    entry.kind = static_cast<TextEntryKind>(kindEdit->currentData().toInt());
    entry.title = title->text();
    if (author) {
        entry.author = author->text();
        entry.content = content->toPlainText();
    }
    if (categoryEdit->isEnabled()) {
        const int categoryId = categoryEdit->currentData().toInt();
        entry.categoryId = categoryId != 0 ? std::optional{categoryId} : std::nullopt;
    }
    return entry;
}

void TextCollectionView::openCategoriesDialog() {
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

    const auto populateCategories = [list, rename, remove](const std::vector<TextCategory> &available) {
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
    connect(&apiClient, &ApiClient::textEntriesReceived, &dialog,
            [populateCategories](const std::vector<TextEntry> &,
                                 const std::vector<TextCategory> &available) {
                populateCategories(available);
            });
    connect(add, &QPushButton::clicked, &dialog, [this, &dialog] {
        const auto name = showTextInputDialog(&dialog, "Kategorie erstellen", "Name");
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveTextCategory(0, *name);
        }
    });
    connect(rename, &QPushButton::clicked, &dialog, [this, &dialog, list] {
        const auto *selected = list->currentItem();
        const int id = selected->data(Qt::UserRole).toInt();
        const auto name = showTextInputDialog(&dialog, "Kategorie umbenennen", "Name", "Speichern", selected->text());
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveTextCategory(id, *name);
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, &dialog, list] {
        const auto *selected = list->currentItem();
        const int id = selected->data(Qt::UserRole).toInt();
        if (QMessageBox::question(&dialog, "Kategorie löschen",
                QString("Kategorie „%1“ und ihre Zuordnungen löschen?").arg(selected->text()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            apiClient.deleteTextCategory(id);
        }
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    dialog.exec();
}
