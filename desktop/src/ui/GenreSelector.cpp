#include "GenreSelector.h"

#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int chipHeight = 26;
constexpr int allIndex = 0;
constexpr int standaloneIndex = 1;

constexpr auto chipStyle = R"(
    QPushButton#genreOption, QFrame#selectedGenre {
        background: ${surfaceInput};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusLg}px;
        font-size: ${fontCaption}px;
    }
    QFrame#selectedGenre { background: ${stateSelected}; }
    QPushButton#genreOption[subGenre="true"] { background: ${surfaceRaised}; }
    QPushButton#genreOption[mainGenre="true"], QLabel#genreName[mainGenre="true"] {
        font-weight: ${fontWeightEmphasis};
    }
    QPushButton#genreOption[subGenre="true"], QLabel#genreName[subGenre="true"], QLabel#genreEmpty {
        color: ${textSecondary};
    }
    QPushButton#genreOption {
        color: ${textPrimary};
        padding: 0 ${spaceMd}px;
    }
    QLabel#genreName {
        font-size: ${fontCaption}px;
    }
    QToolButton#removeGenre {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusLg}px;
        padding: 0;
    }
    QPushButton#genreOption:enabled:hover,
    QToolButton#removeGenre:enabled:hover { background: ${stateHover}; }
    QPushButton#genreOption:enabled:pressed,
    QToolButton#removeGenre:enabled:pressed { background: ${statePressed}; }
    QPushButton#genreOption:focus,
    QToolButton#removeGenre:focus { border-color: ${borderFocus}; }
    QPushButton#genreOption:disabled { color: ${textDisabled}; }
)";

void setGenreKind(QWidget &widget, const MusicGenre &genre) {
    widget.setProperty("mainGenre", genre.isParent);
    widget.setProperty("subGenre", genre.parentId.has_value());
}

void clearChips(FlowLayout &layout) {
    while (auto *item = layout.takeAt(0)) {
        auto *chip = item->widget();
        chip->hide();
        chip->deleteLater();
        delete item;
    }
}
}

GenreSelector::GenreSelector(std::vector<MusicGenre> genres, std::vector<int> selectedIds, QWidget *parent)
    : QWidget(parent),
      genres(std::move(genres)),
      selectedIds(std::move(selectedIds)),
      selectedChips(new FlowLayout),
      availableChips(new FlowLayout) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(selectedChips);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(controls);
    search = addSearchField(*controls, "Genres suchen");
    filter = addFilterComboBox(*controls, "Genres filtern");
    filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    filter->setMinimumContentsLength(16);
    filter->addItem("Alle Genres");
    filter->addItem("Eigenständige Genres");
    for (const auto &genre : this->genres) {
        if (genre.isParent) {
            filter->addItem(genre.name, genre.id);
        }
    }
    layout->addLayout(availableChips);
    setStyleSheet(Theme::style(chipStyle));

    connect(search, &QLineEdit::textChanged, this, &GenreSelector::refreshAvailable);
    connect(filter, &QComboBox::currentIndexChanged, this, &GenreSelector::refreshAvailable);
    refreshSelected();
    refreshAvailable();
}

const std::vector<int> &GenreSelector::selectedGenreIds() const {
    return selectedIds;
}

void GenreSelector::refreshSelected() {
    clearChips(*selectedChips);
    for (const auto &genre : genres) {
        if (std::ranges::find(selectedIds, genre.id) == selectedIds.end()) {
            continue;
        }
        auto *chip = new QFrame(this);
        chip->setObjectName("selectedGenre");
        chip->setFixedHeight(chipHeight);
        auto *row = new QHBoxLayout(chip);
        row->setContentsMargins(Theme::metric("spaceMd"), 0, Theme::metric("spaceXs"), 0);
        row->setSpacing(Theme::metric("spaceTight"));

        auto *label = new QLabel(genre.name, chip);
        label->setObjectName("genreName");
        setGenreKind(*label, genre);
        label->setTextFormat(Qt::PlainText);
        label->setMinimumWidth(1);
        label->setToolTip(genre.name);
        row->addWidget(label, 1);
        auto *remove = createRemoveButton(chip, QString("„%1“ entfernen").arg(genre.name));
        remove->setObjectName("removeGenre");
        remove->setIcon(Icons::get(Icons::Close));
        remove->setIconSize(Theme::iconSize("iconTiny"));
        remove->setFixedSize(20, 20);
        remove->setFocusPolicy(Qt::StrongFocus);
        remove->setCursor(Qt::PointingHandCursor);
        row->addWidget(remove);
        connect(remove, &QToolButton::clicked, this, [this, id = genre.id] {
            std::erase(selectedIds, id);
            refreshSelected();
            refreshAvailable();
            emit selectionChanged();
        });

        selectedChips->addWidget(chip);
    }
}

void GenreSelector::refreshAvailable() {
    clearChips(*availableChips);
    const QString query = search->text().trimmed();
    const int group = filter->currentIndex();
    const int parentId = filter->currentData().toInt();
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
        auto *chip = new QPushButton(buttonText, this);
        chip->setObjectName("genreOption");
        setGenreKind(*chip, genre);
        chip->setAutoDefault(false);
        chip->setFixedHeight(chipHeight);
        chip->setMinimumWidth(1);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(genre.name);
        chip->setAccessibleName(genre.name);
        connect(chip, &QPushButton::clicked, this, [this, id = genre.id] {
            selectedIds.push_back(id);
            refreshSelected();
            refreshAvailable();
            emit selectionChanged();
        });

        availableChips->addWidget(chip);
    }
    if (availableChips->count() == 0) {
        auto *empty = new QLabel("Keine passenden Genres", this);
        empty->setObjectName("genreEmpty");
        availableChips->addWidget(empty);
    }
}
