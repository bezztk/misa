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
        const QString front = option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, frontBounds.width());
        painter->drawText(frontBounds, Qt::AlignLeft | Qt::AlignVCenter, front);
        painter->drawText(textBounds, Qt::AlignRight | Qt::AlignVCenter, retention);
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
    connect(&apiClient, &ApiClient::flashcardsChanged, this, [this] {
        if (isVisible()) reload();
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
    for (int row = 0; row < count; ++row) {
        const auto &card = cards[row];
        auto *item = list->item(row);
        if (!item) item = new QListWidgetItem(list);
        item->setText(card.front.simplified());
        const auto level = std::ranges::find(levels, card.retentionClassId, &FlashcardRetentionClass::id);
        const QString retention = level != levels.end() ? formatFlashcardRetention(*level) : QString{};
        item->setData(retentionTextRole, retention);
        item->setData(Qt::AccessibleDescriptionRole, retention);
        widestRetention = qMax(widestRetention, metrics.horizontalAdvance(retention));
    }

    const int scrollbar = list->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, list);
    list->setMinimumWidth(widestRetention + metrics.horizontalAdvance(u'…') + 3 * Theme::metric("spaceMd") + scrollbar);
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
