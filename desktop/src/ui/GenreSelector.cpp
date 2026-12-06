#include "GenreSelector.h"

#include "ContextMenuStyle.h"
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
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int chipHeight = 25;
constexpr int allIndex = 0;
constexpr int standaloneIndex = 1;

constexpr auto chipStyle = R"(
    QToolButton#genreOption, QFrame#selectedGenre {
        background: ${surfaceInput};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        font-size: ${fontCaption}px;
    }
    QFrame#selectedGenre {
        background: ${genreSelectedSurface};
        border-color: ${genreSelectedBorder};
    }
    QToolButton#genreOption[subGenre="true"] { background: ${surfaceRaised}; }
    QToolButton#genreOption[mainGenre="true"], QLabel#genreName[mainGenre="true"] {
        font-weight: ${fontWeightEmphasis};
    }
    QToolButton#genreOption {
        color: ${textPrimary};
        padding: 0 ${spaceSm}px;
    }
    QToolButton#genreOption[subGenre="true"], QLabel#genreName[subGenre="true"] {
        font-style: italic;
    }
    QToolButton#genreOption[subGenre="true"], QLabel#genreEmpty { color: ${textSecondary}; }
    QLabel#genreName {
        color: ${genreSelectedText};
        font-size: ${fontCaption}px;
    }
    QToolButton#removeGenre {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusLg}px;
        padding: 0;
    }
    QToolButton#genreOption:enabled:hover,
    QToolButton#removeGenre:enabled:hover { background: ${stateHover}; }
    QToolButton#genreOption:enabled:pressed,
    QToolButton#removeGenre:enabled:pressed { background: ${statePressed}; }
    QToolButton#genreOption:focus,
    QToolButton#removeGenre:focus { border-color: ${borderFocus}; }
    QToolButton#genreOption:disabled { color: ${textDisabled}; }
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
    selectedChips->setSpacing(Theme::metric("spaceXs"));
    availableChips->setSpacing(Theme::metric("spaceXs"));
    layout->addLayout(selectedChips);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(controls);
    search = addSearchField(*controls, "Genres suchen");
    search->setStyleSheet({});
    filter = addFilterComboBox(*controls, "Genres filtern");
    filter->setProperty(compactComboBoxProperty, true);
    filter->setFixedHeight(Theme::metric("compactFieldHeight"));
    filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    filter->setMinimumContentsLength(14);
    filter->addItem("Alle Genres");
    filter->addItem("Eigenständige Genres");
    for (const auto &genre : this->genres) {
        if (genre.isParent) {
            filter->addItem(genre.name, genre.id);
        }
    }
    layout->addLayout(availableChips);
    layout->addStretch();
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
        row->setContentsMargins(Theme::metric("spaceSm"), 0, Theme::metric("spaceTight"), 0);
        row->setSpacing(Theme::metric("spaceTight"));

        auto *label = new QLabel(genre.name, chip);
        label->setObjectName("genreName");
        setGenreKind(*label, genre);
        label->setTextFormat(Qt::PlainText);
        label->setToolTip(genre.name);
        row->addWidget(label, 1);
        auto *remove = createRemoveButton(chip, QString("„%1“ entfernen").arg(genre.name));
        remove->setObjectName("removeGenre");
        remove->setIcon(Icons::get(Icons::Close));
        remove->setIconSize(Theme::iconSize("iconTiny"));
        remove->setFixedSize(16, 16);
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
        auto *chip = new QToolButton(this);
        chip->setObjectName("genreOption");
        chip->setText(buttonText);
        chip->setToolButtonStyle(Qt::ToolButtonTextOnly);
        setGenreKind(*chip, genre);
        chip->setFixedHeight(chipHeight);
        chip->setFocusPolicy(Qt::StrongFocus);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(genre.name);
        chip->setAccessibleName(genre.name);
        connect(chip, &QToolButton::clicked, this, [this, id = genre.id] {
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
