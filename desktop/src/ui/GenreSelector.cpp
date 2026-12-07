#include "GenreSelector.h"

#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr int chipHeight = 25;

struct GenreGroup {
    const char *name;
    const char *accent;
    Icons::Resource icon;
};

constexpr std::array groups{
    GenreGroup{"Classical", "#C9AD78", Icons::GenreClassical},
    GenreGroup{"Electronic", "#60A5C8", Icons::GenreElectronic},
    GenreGroup{"Hip Hop", "#D49460", Icons::GenreHipHop},
    GenreGroup{"Pop", "#C982AA", Icons::GenrePop},
    GenreGroup{"Rock", "#C47070", Icons::GenreRock},
    GenreGroup{"Eigenständige Genres", "#80B89A", Icons::GenreStandalone},
};
constexpr int standaloneGroup = static_cast<int>(groups.size()) - 1;

constexpr auto chipStyle = R"(
    QToolButton#genreGroup, QToolButton#genreOption, QFrame#selectedGenre {
        background: ${surfaceInput};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        color: ${textPrimary};
        font-size: ${fontCaption}px;
        padding: 0;
    }
    QToolButton#genreGroup { padding: 0 ${spaceSm}px; }
    QLabel#genreName { color: ${textPrimary}; font-size: ${fontCaption}px; }
    QLabel#genreEmpty { color: ${textSecondary}; }
    QLabel#genreCount {
        color: ${textPrimary};
        background: ${stateSelected};
        border: ${borderWidth}px solid transparent;
    }
    QToolButton#removeGenre {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusLg}px;
        padding: 0;
    }
)";

QString selectorStyle() {
    QString style = Theme::style(chipStyle);
    for (int index = 0; index <= standaloneGroup; ++index) {
        const QColor accent(groups[index].accent);
        const QString rgb = QString("%1, %2, %3").arg(accent.red()).arg(accent.green()).arg(accent.blue());
        style += QString(R"(
            QToolButton#genreGroup[group="%1"]:checked, QFrame#selectedGenre[group="%1"] {
                background: rgba(%2, %3);
                border-color: rgba(%2, %4);
            }
            QLabel#genreCount[group="%1"][coOccurrence="true"] { border-color: rgba(%2, 170); }
        )").arg(index).arg(rgb).arg(index == standaloneGroup ? 52 : 35).arg(index == standaloneGroup ? 175 : 120);
        if (index == standaloneGroup) {
            style += QString(R"(
                QToolButton#genreOption[group="%1"] { background: rgba(%2, 43); }
                QLabel#genreName[group="%1"] { color: %3; }
            )").arg(index).arg(rgb).arg(accent.name());
        }
    }
    style += Theme::style(R"(
        QToolButton#genreGroup:enabled:hover, QToolButton#genreOption:enabled:hover,
        QToolButton#removeGenre:enabled:hover { background: ${stateHover}; }
        QToolButton#genreGroup:enabled:pressed, QToolButton#genreOption:enabled:pressed,
        QToolButton#removeGenre:enabled:pressed { background: ${statePressed}; }
        QToolButton#genreGroup:focus, QToolButton#genreOption:focus,
        QToolButton#removeGenre:focus { border-color: ${borderFocus}; }
    )");
    return style;
}

QIcon groupIcon(const int index) {
    static const auto icons = [] {
        std::array<QIcon, groups.size()> result;
        for (size_t group = 0; group < groups.size(); ++group) {
            result[group] = Icons::get(groups[group].icon, QColor(groups[group].accent));
        }
        return result;
    }();
    return icons[index];
}

class GenreOptionButton final : public QToolButton {
public:
    using QToolButton::QToolButton;

    QSize sizeHint() const override {
        return layout()->sizeHint().expandedTo(QSize(0, chipHeight));
    }

    QSize minimumSizeHint() const override {
        return layout()->minimumSize().expandedTo(QSize(0, chipHeight));
    }
};

void addCount(QHBoxLayout &row, const qint64 count, const bool coOccurrence, const int group) {
    if (count == 0) {
        return;
    }
    auto *badge = new QLabel(QString::number(count), row.parentWidget());
    badge->setObjectName("genreCount");
    badge->setProperty("group", group);
    badge->setProperty("coOccurrence", coOccurrence);
    badge->setAlignment(Qt::AlignCenter);
    badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont font = badge->font();
    font.setPixelSize(Theme::metric("fontCaption") - 2);
    badge->setFont(font);
    const int side = qMax(16, badge->fontMetrics().horizontalAdvance(badge->text()) + 6);
    badge->setFixedSize(side, side);
    if (!coOccurrence) {
        badge->setStyleSheet(QString("border-radius: %1px;").arg((side + 1) / 2));
    }
    row.addWidget(badge);
}

QHBoxLayout *createChipRow(QWidget &chip, const MusicGenre &genre, const int group) {
    chip.setProperty("group", group);
    auto *row = new QHBoxLayout(&chip);
    row->setContentsMargins(Theme::metric("spaceSm"), 2, Theme::metric("spaceSm"), 2);
    row->setSpacing(Theme::metric("spaceXs"));

    const QSize iconSize = Theme::iconSize("iconSmall");
    auto *icon = new QLabel(&chip);
    icon->setPixmap(groupIcon(group).pixmap(iconSize, chip.devicePixelRatioF()));
    icon->setFixedSize(iconSize);
    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(icon);

    auto *label = new QLabel(genre.name, &chip);
    label->setObjectName("genreName");
    label->setProperty("group", group);
    label->setTextFormat(Qt::PlainText);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(label, 1);
    addCount(*row, genre.coOccurrenceCount, true, group);
    addCount(*row, genre.usageCount, false, group);

    QStringList stats;
    if (genre.coOccurrenceCount > 0) {
        stats.append(QString("Gemeinsames Vorkommen · %1").arg(genre.coOccurrenceCount));
    }
    if (genre.usageCount > 0) {
        stats.append(QString("Gesamthäufigkeit · %1").arg(genre.usageCount));
    }
    chip.setAccessibleName(genre.name);
    chip.setAccessibleDescription(stats.join('\n'));
    stats.prepend(genre.name);
    chip.setToolTip(stats.join('\n'));
    return row;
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
    layout->addLayout(controls);
    search = addSearchField(*controls, "Genres suchen");
    search->setStyleSheet({});

    auto *filters = new FlowLayout;
    filters->setSpacing(Theme::metric("spaceXs"));
    for (int index = 0; index <= standaloneGroup; ++index) {
        auto *filter = new QToolButton(this);
        filter->setObjectName("genreGroup");
        filter->setProperty("group", index);
        filter->setText(QString::fromUtf8(groups[index].name));
        filter->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        filter->setIcon(groupIcon(index));
        filter->setIconSize(Theme::iconSize("iconSmall"));
        filter->setFixedHeight(chipHeight);
        filter->setCheckable(true);
        filter->setFocusPolicy(Qt::StrongFocus);
        filter->setCursor(Qt::PointingHandCursor);
        groupFilters.append(filter);
        filters->addWidget(filter);
        connect(filter, &QToolButton::toggled, this, &GenreSelector::refreshAvailable);
    }
    layout->addLayout(filters);
    layout->addLayout(availableChips);
    layout->addStretch();
    setStyleSheet(selectorStyle());

    connect(search, &QLineEdit::textChanged, this, &GenreSelector::refreshAvailable);
    setGenres(std::move(genres));
}

const std::vector<int> &GenreSelector::selectedGenreIds() const {
    return selectedIds;
}

void GenreSelector::setGenres(std::vector<MusicGenre> updatedGenres) {
    genres = std::move(updatedGenres);
    groupByParentId.clear();
    for (const auto &genre : genres) {
        if (genre.isParent) {
            for (int index = 0; index < standaloneGroup; ++index) {
                if (genre.name == QString::fromUtf8(groups[index].name)) {
                    groupByParentId.insert(genre.id, index);
                    break;
                }
            }
        }
    }
    refreshSelected();
    refreshAvailable();
}

int GenreSelector::groupIndex(const MusicGenre &genre) const {
    const auto parentId = genre.isParent ? std::optional{genre.id} : genre.parentId;
    return parentId ? groupByParentId.value(*parentId, standaloneGroup) : standaloneGroup;
}

void GenreSelector::updateSelection() {
    for (auto &genre : genres) {
        genre.coOccurrenceCount = 0;
    }
    refreshSelected();
    refreshAvailable();
    emit selectionChanged();
}

void GenreSelector::refreshSelected() {
    clearChips(*selectedChips);
    for (const auto &genre : genres) {
        if (std::ranges::find(selectedIds, genre.id) == selectedIds.end()) {
            continue;
        }
        auto *chip = new QFrame(this);
        chip->setObjectName("selectedGenre");
        chip->setMinimumHeight(chipHeight);
        auto *row = createChipRow(*chip, genre, groupIndex(genre));
        row->setContentsMargins(Theme::metric("spaceSm"), 2, Theme::metric("spaceTight"), 2);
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
            updateSelection();
        });
        selectedChips->addWidget(chip);
    }
}

void GenreSelector::refreshAvailable() {
    clearChips(*availableChips);
    const QString query = search->text().trimmed();
    const bool anyFilter = std::ranges::any_of(groupFilters, &QToolButton::isChecked);
    std::vector<const MusicGenre *> available;
    for (const auto &genre : genres) {
        if (genre.isParent || (anyFilter && !groupFilters[groupIndex(genre)]->isChecked())
            || !genre.name.contains(query, Qt::CaseInsensitive)
            || std::ranges::find(selectedIds, genre.id) != selectedIds.end()) {
            continue;
        }
        available.push_back(&genre);
    }
    std::ranges::stable_sort(available, [](const MusicGenre *left, const MusicGenre *right) {
        if (left->coOccurrenceCount != right->coOccurrenceCount) {
            return left->coOccurrenceCount > right->coOccurrenceCount;
        }
        if (left->usageCount != right->usageCount) {
            return left->usageCount > right->usageCount;
        }
        return QString::localeAwareCompare(left->name, right->name) < 0;
    });

    for (const auto *genre : available) {
        auto *chip = new GenreOptionButton(this);
        chip->setObjectName("genreOption");
        createChipRow(*chip, *genre, groupIndex(*genre));
        chip->setFocusPolicy(Qt::StrongFocus);
        chip->setCursor(Qt::PointingHandCursor);
        connect(chip, &QToolButton::clicked, this, [this, id = genre->id] {
            selectedIds.push_back(id);
            updateSelection();
        });
        availableChips->addWidget(chip);
    }
    if (available.empty()) {
        auto *empty = new QLabel("Keine passenden Genres", this);
        empty->setObjectName("genreEmpty");
        availableChips->addWidget(empty);
    }
}
