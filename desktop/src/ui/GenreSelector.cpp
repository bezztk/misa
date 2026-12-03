#include "GenreSelector.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int maxColumns = 4;
constexpr int columnWidth = 180;
constexpr int cardHeight = 26;
constexpr int allIndex = 0;
constexpr int standaloneIndex = 1;

constexpr auto cardStyle = R"(
    QPushButton#genreOption, QFrame#selectedGenre {
        background: ${surfaceInput};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QPushButton#genreOption {
        color: ${textPrimary};
        text-align: left;
        padding: 0 ${spaceSm}px;
        min-height: 0;
        min-width: 0;
    }
    QPushButton#genreOption:enabled:hover,
    QToolButton#removeGenre:enabled:hover { background: ${stateHover}; }
    QPushButton#genreOption:enabled:pressed,
    QToolButton#removeGenre:enabled:pressed { background: ${statePressed}; }
    QPushButton#genreOption:focus,
    QToolButton#removeGenre:focus { border-color: ${borderFocus}; }
    QToolButton#removeGenre { border-color: transparent; }
    QPushButton#genreOption:disabled { color: ${textDisabled}; }
)";

QGridLayout *createCardGrid(QScrollArea &area) {
    area.setWidgetResizable(true);
    area.setFrameShape(QFrame::NoFrame);
    area.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *grid = new QGridLayout(content);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(Theme::metric("spaceXs"));
    grid->setAlignment(Qt::AlignTop);
    grid->setColumnStretch(0, 1);
    area.setWidget(content);
    return grid;
}

void clearCards(QGridLayout &grid) {
    while (auto *item = grid.takeAt(0)) {
        auto *card = item->widget();
        card->hide();
        card->deleteLater();
        delete item;
    }
}

void fitCards(QScrollArea &area, const QGridLayout &grid, const int columns, const int cardCount, const int maxRows) {
    const int rows = std::clamp((cardCount + columns - 1) / columns, 1, maxRows);
    area.setFixedHeight(rows * cardHeight + (rows - 1) * grid.verticalSpacing());
}
}

GenreSelector::GenreSelector(std::vector<MusicGenre> genres, std::vector<int> selectedIds, QWidget *parent)
    : QWidget(parent),
      genres(std::move(genres)),
      selectedIds(std::move(selectedIds)),
      selectedArea(new QScrollArea(this)),
      availableArea(new QScrollArea(this)),
      selectedCards(createCardGrid(*selectedArea)),
      availableCards(createCardGrid(*availableArea)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->addWidget(selectedArea);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(controls);
    search = addSearchField(*controls, "Genres suchen");
    filter = addFilterComboBox(*controls, "Genres filtern");
    filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    filter->setMinimumContentsLength(12);
    filter->addItem("All");
    filter->addItem("Eigenständige Genres");
    for (const auto &genre : this->genres) {
        if (genre.isParent) {
            filter->addItem(genre.name, genre.id);
        }
    }
    layout->addWidget(availableArea);
    setStyleSheet(Theme::style(cardStyle));

    connect(search, &QLineEdit::textChanged, this, &GenreSelector::refreshAvailable);
    connect(filter, &QComboBox::currentIndexChanged, this, &GenreSelector::refreshAvailable);
    refreshSelected();
    refreshAvailable();
}

const std::vector<int> &GenreSelector::selectedGenreIds() const {
    return selectedIds;
}

void GenreSelector::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    const int newColumns = std::clamp(event->size().width() / columnWidth, 1, maxColumns);
    if (newColumns == columns) {
        return;
    }

    columns = newColumns;
    for (int column = 0; column < maxColumns; ++column) {
        const int stretch = column < columns ? 1 : 0;
        selectedCards->setColumnStretch(column, stretch);
        availableCards->setColumnStretch(column, stretch);
    }
    refreshSelected();
    refreshAvailable();
}

void GenreSelector::refreshSelected() {
    clearCards(*selectedCards);
    int index = 0;
    for (const auto &genre : genres) {
        if (std::ranges::find(selectedIds, genre.id) == selectedIds.end()) {
            continue;
        }
        auto *card = new QFrame(selectedArea->widget());
        card->setObjectName("selectedGenre");
        card->setFixedHeight(cardHeight);
        auto *row = new QHBoxLayout(card);
        row->setContentsMargins(Theme::metric("spaceSm"), 0, Theme::metric("borderWidth"), 0);
        row->setSpacing(Theme::metric("spaceXs"));

        auto *label = new QLabel(genre.name, card);
        label->setTextFormat(Qt::PlainText);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setToolTip(genre.name);
        row->addWidget(label, 1);
        auto *remove = createRemoveButton(card, QString("„%1“ entfernen").arg(genre.name));
        remove->setObjectName("removeGenre");
        remove->setFixedSize(cardHeight - 2, cardHeight - 2);
        row->addWidget(remove);
        connect(remove, &QToolButton::clicked, this, [this, id = genre.id] {
            std::erase(selectedIds, id);
            refreshSelected();
            refreshAvailable();
        });

        selectedCards->addWidget(card, index / columns, index % columns);
        ++index;
    }
    fitCards(*selectedArea, *selectedCards, columns, index, 2);
    selectedArea->setVisible(index > 0);
}

void GenreSelector::refreshAvailable() {
    clearCards(*availableCards);
    const QString query = search->text().trimmed();
    const int group = filter->currentIndex();
    const int parentId = filter->currentData().toInt();
    int index = 0;
    for (const auto &genre : genres) {
        const bool matchesGroup = group == allIndex
            || (group == standaloneIndex && !genre.parentId && !genre.isParent)
            || (group > standaloneIndex && (genre.id == parentId || genre.parentId == parentId));
        if (!matchesGroup || !genre.name.contains(query, Qt::CaseInsensitive)
            || std::ranges::find(selectedIds, genre.id) != selectedIds.end()) {
            continue;
        }
        QString buttonText = genre.name;
        buttonText.replace('&', "&&");
        auto *card = new QPushButton(buttonText, availableArea->widget());
        card->setObjectName("genreOption");
        card->setAutoDefault(false);
        card->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        card->setFixedHeight(cardHeight);
        card->setToolTip(genre.name);
        card->setAccessibleName(genre.name);
        connect(card, &QPushButton::clicked, this, [this, id = genre.id] {
            selectedIds.push_back(id);
            refreshSelected();
            refreshAvailable();
        });

        availableCards->addWidget(card, index / columns, index % columns);
        ++index;
    }
    if (index == 0) {
        auto *empty = new QLabel("Keine passenden Genres", availableArea->widget());
        empty->setFixedHeight(cardHeight);
        availableCards->addWidget(empty, 0, 0, 1, columns);
    }
    fitCards(*availableArea, *availableCards, columns, index, 4);
}
