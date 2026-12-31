#include "TextCollectionView.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "DialogUtils.h"
#include "EntityContextMenu.h"
#include "SidebarNavigation.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

constexpr int textEntryEntityTypeId = 31;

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

class EntryTags final : public QWidget {
public:
    explicit EntryTags(const AssignedTags &tags, QWidget *parent) : QWidget(parent) {
        auto detailFont = font();
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        setFont(detailFont);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        setContextMenuPolicy(Qt::NoContextMenu);

        QStringList labels;
        for (const auto &tag : tags) {
            auto chip = ChipStyle::tag(tag);
            labels.append(chip.label);
            chips.append(std::move(chip));
        }
        setAccessibleName(labels.join(" · "));
        auto tooltip = labels.join(u'\n').toHtmlEscaped();
        tooltip.replace(u'\n', QStringLiteral("<br>"));
        setToolTip(QStringLiteral("<qt>%1</qt>").arg(tooltip));
    }

    QSize sizeHint() const override {
        const auto metrics = fontMetrics();
        return {ChipStyle::preferredWidth(chips, metrics), metrics.height() + Theme::metric("spaceXs")};
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setFont(font());
        ChipStyle::paint(painter, chips, fontMetrics(), rect());
    }

private:
    ChipStyle::Chips chips;
};

}

TextCollectionView::TextCollectionView(ApiClient &apiClient, QWidget *parent)
    : ViewTemplate("Texteinträge suchen", {
          {"Texteintrag erstellen", [this] { openCreateDialog(); }, Icons::get(Icons::Add)},
      }, parent),
      apiClient(apiClient),
      navigation(new SidebarNavigation("Textsammlung-Navigation", this)) {
    addSidebar(navigation);
    setSidebarAvailable(false);
    connect(navigation, &SidebarNavigation::entryChanged, this, &TextCollectionView::renderCards);

    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Textsammlung");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    scroll->viewport()->setAutoFillBackground(false);
    addContentWidget(scroll);

    connect(this, &ViewTemplate::searchTextChanged, this, &TextCollectionView::renderCards);
    connect(&apiClient, &ApiClient::textEntriesReceived, this,
            [this](const std::vector<TextEntry> &receivedEntries) {
                entries = receivedEntries;
                renderCards();
            });
    const auto reload = [this] { this->apiClient.getTextEntries(); };
    connect(&apiClient, &ApiClient::textEntriesChanged, this, reload);
    connect(&apiClient, &ApiClient::tagCatalogChanged, this, [this, reload] {
        refreshPrimaryClassification();
        reload();
    });
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this, reload](const int entityId) {
        if (std::ranges::contains(entries, entityId, &TextEntry::entityId)) {
            reload();
        }
    });
    refreshPrimaryClassification();
    reload();
}

void TextCollectionView::refreshPrimaryClassification() {
    const int revision = ++classificationRevision;
    apiClient.getTagCatalog(*this, [this, revision](std::optional<TagCatalog> catalog) {
        if (revision != classificationRevision || !catalog) {
            return;
        }

        const auto classification = std::ranges::find(catalog->primaryClassifications, textEntryEntityTypeId,
                                                       &PrimaryTagClassification::entityTypeId);
        std::vector<SidebarNavigation::Entry> filters;
        if (classification != catalog->primaryClassifications.end() && classification->tagGroupId) {
            filters.push_back({0, "Alle Texte", Icons::get(Icons::Quotes)});
            std::ranges::stable_sort(catalog->tags, ChipStyle::tagDisplayOrder);
            for (const auto &tag : catalog->tags) {
                if (tag.effectiveGroupId == classification->tagGroupId) {
                    filters.push_back({tag.id, tag.name});
                }
            }
        }

        const int previousFilter = navigation->currentId();
        const bool firstClassification = navigation->count() == 0;
        navigation->setEntries(filters);
        setSidebarAvailable(!filters.empty());
        if (firstClassification && !filters.empty()) {
            setSidebarExpanded(true);
        }
        if (previousFilter != navigation->currentId()) {
            renderCards();
        }
    });
}

void TextCollectionView::renderCards() {
    const QString query = searchText().trimmed();
    const int classificationTagId = navigation->currentId();
    const int scrollPosition = scroll->verticalScrollBar()->value();
    auto *cards = new QWidget;
    cards->setStyleSheet(Theme::style("QWidget#textEntry:hover { background: ${stateHover}; }"));
    auto *list = new QVBoxLayout(cards);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(0);
    list->setAlignment(Qt::AlignTop);
    const int detailFontSize = Theme::metric("fontCaption");
    const auto detailStyle = Theme::style("color: ${textSecondary};");
    int shown = 0;
    for (const auto &entry : entries) {
        if (classificationTagId && !std::ranges::contains(entry.tags, classificationTagId, &AssignedTag::id)) {
            continue;
        }
        if (!entry.content.contains(query, Qt::CaseInsensitive)
            && !entry.title.contains(query, Qt::CaseInsensitive)
            && !entry.author.contains(query, Qt::CaseInsensitive)
            && !entry.bookTitle.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (list->count() > 0) {
            auto *separator = new QFrame(cards);
            separator->setFixedHeight(Theme::metric("borderWidth"));
            separator->setStyleSheet(Theme::style("background: ${textCollectionDivider};"));
            list->addWidget(separator);
        }

        auto *card = new QWidget(cards);
        card->setObjectName("textEntry");
        card->setAttribute(Qt::WA_Hover);
        card->setAttribute(Qt::WA_StyledBackground);
        auto *cardLayout = new QVBoxLayout(card);
        const int horizontal = Theme::metric("spaceXl");
        const int vertical = Theme::metric("spaceLg");
        cardLayout->setContentsMargins(horizontal, vertical, horizontal, vertical);
        cardLayout->setSpacing(Theme::metric("spaceXs"));

        QHBoxLayout *heading = nullptr;
        if (!entry.tags.isEmpty()) {
            heading = new QHBoxLayout;
            heading->setSpacing(Theme::metric("spaceSm"));
            cardLayout->addLayout(heading);
        }
        if (!entry.title.isEmpty()) {
            auto *title = entryLabel(card, 17, Theme::fontWeight("fontWeightEmphasis"));
            title->setText(entry.title);
            if (heading) {
                auto policy = title->sizePolicy();
                policy.setHorizontalPolicy(QSizePolicy::Preferred);
                title->setSizePolicy(policy);
                heading->addWidget(title, 0, Qt::AlignTop);
            } else {
                cardLayout->addWidget(title);
            }
        }
        if (heading) {
            heading->addWidget(new EntryTags(entry.tags, card), 0, Qt::AlignTop);
            heading->addStretch();
        }

        auto *content = entryLabel(card, 15);
        content->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        content->setTextFormat(Qt::RichText);
        content->setText(QStringLiteral("<p style=\"margin: 0; white-space: pre-wrap; line-height: 135%;\">%1</p>")
                             .arg(entry.content.toHtmlEscaped()));
        cardLayout->addWidget(content);

        if (!entry.author.isEmpty()) {
            auto *author = entryLabel(card, detailFontSize);
            author->setText(entry.author);
            author->setStyleSheet(detailStyle);
            cardLayout->addWidget(author);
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
            cardLayout->addWidget(book);
        }

        card->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(card, &QWidget::customContextMenuRequested, this, [this, card, entry](const QPoint &position) {
            showEntryMenu(entry, card->mapToGlobal(position));
        });
        list->addWidget(card);
        ++shown;
    }
    setStatusCount(shown, "Text", "Texte");
    scroll->setWidget(cards);
    cards->setAutoFillBackground(false);
    scroll->verticalScrollBar()->setValue(scrollPosition);
}

void TextCollectionView::showEntryMenu(TextEntry entry, const QPoint &position) {
    const int entityId = entry.entityId;
    EntityContextMenu::popup(*this, apiClient, textEntryEntityTypeId, entityId, position, {
        .edit = [this, entry = std::move(entry)] { openEntryDialog(entry); },
        .remove = [this, entityId] {
            if (QMessageBox::question(this, "Texteintrag löschen", "Diesen Eintrag löschen?",
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteTextEntry(entityId);
            }
        }
    });
}

void TextCollectionView::openCreateDialog() {
    openEntryDialog({});
}

void TextCollectionView::openEntryDialog(TextEntry entry) {
    if (const auto edited = showTextEntryDialog(this, std::move(entry))) {
        apiClient.saveTextEntry(*edited);
    }
}

std::optional<TextEntry> showTextEntryDialog(QWidget *parent, TextEntry entry) {
    const bool creating = entry.entityId == 0;
    const bool bookEntry = entry.isFromBook();
    QDialog dialog(parent);
    dialog.setWindowTitle(creating ? "Texteintrag erstellen" : "Texteintrag bearbeiten");
    auto *form = new QFormLayout(&dialog);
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
    if (bookEntry) {
        title->setFocus();
    } else {
        content->setFocus();
    }
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    entry.title = title->text();
    if (author) {
        entry.author = author->text();
        entry.content = content->toPlainText();
    }
    return entry;
}
