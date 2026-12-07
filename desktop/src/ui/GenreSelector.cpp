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
constexpr int chipHeight = 28;
constexpr int filterHeight = 27;
constexpr int columnGap = 6;
constexpr int rowGap = 10;
constexpr int countHeight = 16;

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
    QToolButton#genreGroup {
        background: ${surfaceRaised};
        border: ${borderWidth}px solid ${borderSubtle};
        border-bottom-width: ${accentBorderWidth}px;
        border-top-left-radius: ${radiusMd}px;
        border-top-right-radius: ${radiusMd}px;
        color: ${textSecondary};
        font-size: ${fontCaption}px;
        font-weight: ${fontWeightMedium};
        padding: 0 ${spaceSm}px;
    }
    QToolButton#genreGroup:checked { color: ${textPrimary}; }
    QToolButton#genreGroup:enabled:hover { background: ${stateHover}; }
    QToolButton#genreGroup:enabled:pressed { background: ${statePressed}; }
    QToolButton#genreGroup:focus {
        border-top-color: ${borderFocus};
        border-right-color: ${borderFocus};
        border-left-color: ${borderFocus};
    }
    QToolButton#genreOption, QFrame#selectedGenre {
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        padding: 0;
    }
    QLabel#genreName { color: ${textPrimary}; font-size: ${fontCaption}px; }
    QLabel#genreEmpty { color: ${textSecondary}; }
    QLabel#genreCoOccurrence, QLabel#genreUsage {
        border: none;
        padding: 0;
    }
    QLabel#genreCoOccurrence {
        color: ${textPrimary};
        border-radius: ${radiusSm}px;
    }
    QLabel#genreUsage {
        color: ${textSecondary};
        background: ${stateSelected};
        border-radius: ${radiusLg}px;
    }
    QToolButton#removeGenre {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        padding: 0;
    }
    QToolButton#removeGenre:enabled:hover { background: ${stateHover}; }
    QToolButton#removeGenre:enabled:pressed { background: ${statePressed}; }
    QToolButton#genreOption:focus, QToolButton#removeGenre:focus { border-color: ${borderFocus}; }
)";

QString selectorStyle() {
    QString style = Theme::style(chipStyle);
    for (int index = 0; index <= standaloneGroup; ++index) {
        const QColor accent(groups[index].accent);
        const QString rgb = QString("%1, %2, %3").arg(accent.red()).arg(accent.green()).arg(accent.blue());
        const int tint = index == standaloneGroup ? 37 : 27;
        style += QString(R"(
            QToolButton#genreGroup[group="%1"]:checked {
                background: rgba(%2, 55);
                border-bottom-color: %3;
            }
            QToolButton#genreGroup[group="%1"]:checked:hover { background: rgba(%2, 71); }
            QToolButton#genreGroup[group="%1"]:checked:pressed { background: rgba(%2, 87); }
            QToolButton#genreOption[group="%1"] { background: rgba(%2, %4); }
            QToolButton#genreOption[group="%1"]:enabled:hover { background: rgba(%2, %5); }
            QToolButton#genreOption[group="%1"]:enabled:pressed { background: rgba(%2, %6); }
            QFrame#selectedGenre[group="%1"] {
                background: rgba(%2, %6);
                border-color: rgba(%2, 170);
            }
            QLabel#genreCoOccurrence[group="%1"] { background: rgba(%2, 95); }
        )").arg(index).arg(rgb).arg(accent.name()).arg(tint).arg(tint + 15).arg(tint + 30);
        if (index == standaloneGroup) {
            style += QString("QLabel#genreName[group=\"%1\"] { color: %2; }").arg(index).arg(accent.name());
        }
    }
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
    badge->setObjectName(coOccurrence ? "genreCoOccurrence" : "genreUsage");
    badge->setProperty("group", group);
    badge->setAlignment(Qt::AlignCenter);
    badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont font = badge->font();
    font.setPixelSize(Theme::metric("fontCaption") - 2);
    badge->setFont(font);
    const int width = badge->fontMetrics().horizontalAdvance(badge->text()) + 2 * Theme::metric("spaceTight");
    badge->setFixedSize(qMax(countHeight, width), countHeight);
    row.addWidget(badge, 0, Qt::AlignVCenter);
}

QHBoxLayout *createChipRow(QWidget &chip, const MusicGenre &genre, const int group) {
    chip.setProperty("group", group);
    auto *row = new QHBoxLayout(&chip);
    const int inset = Theme::metric("spaceSm");
    row->setContentsMargins(inset, 0, inset, 0);
    row->setSpacing(Theme::metric("spaceXs"));

    const QSize iconSize = Theme::iconSize("iconSmall");
    auto *icon = new QLabel(&chip);
    icon->setPixmap(groupIcon(group).pixmap(iconSize, chip.devicePixelRatioF()));
    icon->setFixedSize(iconSize);
    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(icon, 0, Qt::AlignVCenter);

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
    layout->setSpacing(rowGap);
    auto *filters = new FlowLayout;
    for (auto *flow : {selectedChips, filters, availableChips}) {
        flow->setSpacing(columnGap);
        flow->setRowSpacing(rowGap);
    }
    layout->addLayout(selectedChips);

    auto *controls = new QHBoxLayout;
    layout->addLayout(controls);
    search = addSearchField(*controls, "Genres suchen");
    search->setFixedHeight(36);
    search->addAction(Icons::get(Icons::Search, Theme::color("textSecondary")), QLineEdit::LeadingPosition);
    search->setStyleSheet(search->styleSheet() + Theme::style(R"(
        QLineEdit {
            background: ${surfaceRaised};
            border-color: ${borderSubtle};
            border-radius: ${radiusMd}px;
        }
        QLineEdit:hover:!focus { border-color: ${borderControl}; }
    )"));

    for (int index = 0; index <= standaloneGroup; ++index) {
        auto *filter = new QToolButton(this);
        filter->setObjectName("genreGroup");
        filter->setProperty("group", index);
        filter->setText(QString::fromUtf8(groups[index].name));
        filter->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        filter->setIcon(groupIcon(index));
        filter->setIconSize(Theme::iconSize("iconSmall"));
        filter->setFixedHeight(filterHeight);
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
        chip->setFixedHeight(chipHeight);
        auto *row = createChipRow(*chip, genre, groupIndex(genre));
        row->setContentsMargins(Theme::metric("spaceSm"), 0, Theme::metric("spaceXs"), 0);
        auto *remove = createRemoveButton(chip, QString("„%1“ entfernen").arg(genre.name));
        remove->setObjectName("removeGenre");
        remove->setIcon(Icons::get(Icons::Close, Theme::color("textSecondary")));
        remove->setIconSize(Theme::iconSize("iconTiny"));
        remove->setFixedSize(18, 18);
        remove->setFocusPolicy(Qt::StrongFocus);
        remove->setCursor(Qt::PointingHandCursor);
        row->addWidget(remove, 0, Qt::AlignVCenter);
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
