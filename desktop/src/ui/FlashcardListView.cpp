#include "FlashcardListView.h"

#include "../api/ApiClient.h"
#include "LearningUi.h"
#include "ListUi.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QVariant>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

constexpr int retentionTextRole = Qt::UserRole + 1;
constexpr int documentNameRole = Qt::UserRole + 2;
constexpr int rowHeight = 34;

class FlashcardRowDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, rowHeight};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option, false);

        const int inset = Theme::metric("spaceMd");
        const QRect textBounds = option.rect.adjusted(inset, 0, -inset, 0);
        const QString retention = index.data(retentionTextRole).toString();
        const int retentionWidth = option.fontMetrics.horizontalAdvance(retention);
        QRect frontBounds = textBounds;
        if (!retention.isEmpty()) {
            frontBounds.setWidth(qMax(0, textBounds.width() - retentionWidth - inset));
        }

        painter->setFont(option.font);
        painter->setPen(option.palette.text().color());
        painter->drawText(textBounds, Qt::AlignRight | Qt::AlignVCenter, retention);

        const QString frontText = index.data().toString();
        const QString documentName = index.data(documentNameRole).toString();
        const auto &metrics = option.fontMetrics;
        const int gap = Theme::metric("spaceSm");
        const int padding = Theme::metric("spaceXs");
        const int ellipsisWidth = metrics.horizontalAdvance(u'…');
        int tagWidth = 0;
        const int maxFrontWidth = frontBounds.width() - gap - ellipsisWidth - 2 * padding;
        if (!documentName.isEmpty() && maxFrontWidth >= ellipsisWidth) {
            const int minFrontWidth = std::min({metrics.horizontalAdvance(frontText), frontBounds.width() / 2, maxFrontWidth});
            const int available = frontBounds.width() - minFrontWidth - gap - 2 * padding;
            tagWidth = qMin(available, metrics.horizontalAdvance(documentName)) + 2 * padding;
            frontBounds.setWidth(frontBounds.width() - tagWidth - gap);
        }

        const QString front = metrics.elidedText(frontText, Qt::ElideRight, frontBounds.width());
        painter->drawText(frontBounds, Qt::AlignLeft | Qt::AlignVCenter, front);
        if (tagWidth > 0) {
            const int height = qMin(option.rect.height(), metrics.height() + padding);
            const QRect tag(
                frontBounds.left() + metrics.horizontalAdvance(front) + gap,
                option.rect.top() + (option.rect.height() - height) / 2, tagWidth, height
            );
            const int radius = Theme::metric("radiusMd");
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::color("surfaceInput"));
            painter->drawRoundedRect(tag, radius, radius);
            painter->setPen(Theme::color("textSecondary"));
            const QString label = metrics.elidedText(documentName, Qt::ElideRight, tagWidth - 2 * padding);
            painter->drawText(tag, Qt::AlignCenter, label);
        }
        painter->restore();
    }
};

} // namespace

FlashcardListView::FlashcardListView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const int gap = Theme::metric("spaceMd");
    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(gap, gap, gap, gap);
    filters->setSpacing(Theme::metric("spaceSm"));
    search = addSearchField(*filters, "Lernkarten durchsuchen");
    assignment = addFilterComboBox(*filters, "Zuordnung der Lernkarten");
    assignment->addItem("Alle");
    assignment->addItem("Nicht zugeordnet", false);
    assignment->addItem("Zugeordnet", true);
    retentionFilter = addFilterComboBox(*filters, "Erinnerungswahrscheinlichkeit");
    refreshRetentionFilter();
    layout->addLayout(filters);

    list = new QListWidget(this);
    list->setAccessibleName("Langzeitlernkarten");
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setMouseTracking(true);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setItemDelegate(new FlashcardRowDelegate(list));
    layout->addWidget(list, 1);

    list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list, &QListWidget::customContextMenuRequested, this, &FlashcardListView::showCardMenu);
    connect(search, &QLineEdit::textChanged, this, &FlashcardListView::applyFilters);
    connect(assignment, &QComboBox::currentIndexChanged, this, &FlashcardListView::applyFilters);
    connect(retentionFilter, &QComboBox::currentIndexChanged, this, &FlashcardListView::applyFilters);
    const auto reloadIfVisible = [this] {
        if (isVisible()) reload();
    };
    connect(&apiClient, &ApiClient::flashcardsChanged, this, reloadIfVisible);
    connect(&apiClient, &ApiClient::documentCreated, this, reloadIfVisible);
    connect(&apiClient, &ApiClient::documentDeleted, this, reloadIfVisible);
    connect(&apiClient, &ApiClient::domainNodeDeleted, this, reloadIfVisible);
    connect(&apiClient, &ApiClient::domainNodeFieldUpdated, this, [reloadIfVisible](int, const DomainNodeField field) {
        if (field == DomainNodeField::Name) reloadIfVisible();
    });
    connect(&apiClient, &ApiClient::metadataReceived, this, [this] {
        refreshRetentionFilter();
        renderCards();
    });
}

void FlashcardListView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    reload();
}

void FlashcardListView::reload() {
    const quint64 sequence = ++loadSequence;
    apiClient.getAllFlashcards(*this, [this, sequence](std::vector<Flashcard> received) {
        if (sequence != loadSequence) return;

        cards = std::move(received);
        renderCards();
    });
}

void FlashcardListView::refreshRetentionFilter() {
    const QVariant selected = retentionFilter->currentData();
    const QSignalBlocker blocker(retentionFilter);
    retentionFilter->clear();
    retentionFilter->addItem("Alle Wahrscheinlichkeiten");
    addFlashcardRetentionOptions(*retentionFilter, apiClient.metadata());
    retentionFilter->setCurrentIndex(qMax(0, retentionFilter->findData(selected)));
}

void FlashcardListView::renderCards() {
    const int count = static_cast<int>(cards.size());
    while (list->count() > count) {
        delete list->takeItem(list->count() - 1);
    }

    const auto &levels = apiClient.metadata().flashcardRetentionClasses;
    const auto metrics = list->fontMetrics();
    int widestRetention = 0;
    bool hasDocumentTags = false;
    for (int row = 0; row < count; ++row) {
        const auto &card = cards[row];
        auto *item = list->item(row);
        if (!item) item = new QListWidgetItem(list);
        item->setText(card.front.simplified());
        const auto level = std::ranges::find(levels, card.retentionClassId, &FlashcardRetentionClass::id);
        const QString retention = level != levels.end() ? formatFlashcardRetention(*level) : QString{};
        const QString documentName = card.documentName.simplified();
        hasDocumentTags = hasDocumentTags || !documentName.isEmpty();
        item->setData(retentionTextRole, retention);
        item->setData(documentNameRole, documentName);
        item->setData(Qt::AccessibleDescriptionRole, documentName.isEmpty() || retention.isEmpty()
            ? documentName + retention : documentName + ", " + retention);
        item->setToolTip(documentName.isEmpty() ? QString{} : QStringLiteral("<qt>%1</qt>").arg(documentName.toHtmlEscaped()));
        widestRetention = qMax(widestRetention, metrics.horizontalAdvance(retention));
    }

    const int scrollbar = list->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, list);
    const int ellipsisWidth = metrics.horizontalAdvance(u'…');
    const int tagSpace = hasDocumentTags ? ellipsisWidth + Theme::metric("spaceSm") + 2 * Theme::metric("spaceXs") : 0;
    list->setMinimumWidth(widestRetention + ellipsisWidth + tagSpace + 3 * Theme::metric("spaceMd") + scrollbar);
    applyFilters();
}

void FlashcardListView::applyFilters() {
    const QString query = search->text().trimmed();
    const QVariant assigned = assignment->currentData();
    const QVariant retentionClassId = retentionFilter->currentData();
    for (int row = 0; row < list->count(); ++row) {
        const auto &card = cards[row];
        const bool matchesAssignment = !assigned.isValid() || card.domainNodeId.has_value() == assigned.toBool();
        const bool matchesRetention = !retentionClassId.isValid() || card.retentionClassId == retentionClassId.toInt();
        const bool matchesText = card.front.contains(query, Qt::CaseInsensitive);
        list->item(row)->setHidden(!matchesAssignment || !matchesRetention || !matchesText);
    }
}

void FlashcardListView::showCardMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) return;

    const Flashcard card = cards[list->row(item)];
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    const auto *selected = menu.exec(list->viewport()->mapToGlobal(position));
    if (selected == edit) {
        showFlashcardEditDialog(this, apiClient, card);
    } else if (selected == remove && QMessageBox::question(
        this, "Lernkarte löschen", "Diese Lernkarte löschen?") == QMessageBox::Yes) {
        apiClient.deleteFlashcard(card.domainNodeId, card.id);
    }
}
