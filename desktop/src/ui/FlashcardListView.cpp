#include "FlashcardListView.h"

#include "../api/ApiClient.h"
#include "LearningUi.h"
#include "ListUi.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QTableWidget>
#include <QVariant>
#include <QVBoxLayout>

#include <utility>

FlashcardListView::FlashcardListView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const int gap = Theme::metric("spaceMd");
    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(gap, gap, gap, gap);
    search = addSearchField(*filters, "Front und Back durchsuchen");
    assignment = addFilterComboBox(*filters, "Zuordnung der Lernkarten");
    assignment->addItem("Alle");
    assignment->addItem("Nicht zugeordnet", false);
    assignment->addItem("Zugeordnet", true);
    layout->addLayout(filters);

    table = new QTableWidget(0, 2, this);
    table->setAccessibleName("Langzeitlernkarten");
    table->setHorizontalHeaderLabels({"Front", "Back"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setFrameShape(QFrame::NoFrame);
    table->setShowGrid(false);
    table->setWordWrap(true);
    table->setTextElideMode(Qt::ElideNone);
    table->setStyleSheet(Theme::style(Theme::learningTable));
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->verticalHeader()->hide();
    layout->addWidget(table, 1);

    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QTableWidget::customContextMenuRequested, this, &FlashcardListView::showCardMenu);
    connect(search, &QLineEdit::textChanged, this, &FlashcardListView::applyFilters);
    connect(assignment, &QComboBox::currentIndexChanged, this, &FlashcardListView::applyFilters);
    connect(&apiClient, &ApiClient::flashcardsChanged, this, [this] {
        if (isVisible()) reload();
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
        table->setRowCount(static_cast<int>(cards.size()));
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &card = cards[row];
            auto *front = new QTableWidgetItem(card.front);
            auto *back = new QTableWidgetItem(card.back);
            front->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
            back->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
            table->setItem(row, 0, front);
            table->setItem(row, 1, back);
        }
        applyFilters();
    });
}

void FlashcardListView::applyFilters() {
    const QString query = search->text().trimmed();
    const QVariant filter = assignment->currentData();
    for (int row = 0; row < table->rowCount(); ++row) {
        const auto &card = cards[row];
        const bool matchesAssignment = !filter.isValid() || card.domainNodeId.has_value() == filter.toBool();
        const bool matchesText = query.isEmpty() || card.front.contains(query, Qt::CaseInsensitive)
                              || card.back.contains(query, Qt::CaseInsensitive);
        table->setRowHidden(row, !matchesAssignment || !matchesText);
    }
}

void FlashcardListView::showCardMenu(const QPoint &position) {
    const auto *item = table->itemAt(position);
    if (!item) return;

    const Flashcard card = cards[item->row()];
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    const auto *selected = menu.exec(table->viewport()->mapToGlobal(position));
    if (selected == edit) {
        showFlashcardEditDialog(this, apiClient, card);
    } else if (selected == remove && QMessageBox::question(
        this, "Lernkarte löschen", "Diese Lernkarte löschen?") == QMessageBox::Yes) {
        apiClient.deleteFlashcard(card.domainNodeId, card.id);
    }
}
