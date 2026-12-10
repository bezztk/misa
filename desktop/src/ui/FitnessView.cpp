#include "FitnessView.h"

#include "../api/ApiClient.h"
#include "CatalogWidgets.h"
#include "CoverCard.h"
#include "FlowLayout.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int imageAssetRole = Qt::UserRole + 1;
constexpr int equipmentNameRole = Qt::UserRole + 2;

QLabel *label(QWidget *parent, const char *size = "fontBody", const char *weight = "fontWeightNormal") {
    auto *result = new QLabel(parent);
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    auto font = result->font();
    font.setPixelSize(Theme::metric(size));
    font.setWeight(Theme::fontWeight(weight));
    result->setFont(font);
    return result;
}

QList<int> orderedIds(const QHash<int, QString> &names) {
    auto ids = names.keys();
    std::sort(ids.begin(), ids.end(), [&names](const int left, const int right) {
        return QString::localeAwareCompare(names.value(left), names.value(right)) < 0;
    });
    return ids;
}

class FitnessTile final : public QStyledItemDelegate {
public:
    FitnessTile(QListWidget &grid, std::function<QPixmap(int)> preview)
        : QStyledItemDelegate(&grid), grid(grid), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int side = qMax(1, option.rect.width() - Theme::metric("spaceMd"));
        const CoverCardLayout layout{.imageSize = QSize(side, side), .textHeight = catalogTileFooterHeight(),
                                     .hoverOutline = true};
        auto style = option;
        if (style.state.testFlag(QStyle::State_Selected)) style.state |= QStyle::State_HasFocus;
        static const auto placeholder = Icons::get(Icons::Images);
        paintCoverCard(*painter, style, preview(index.data(imageAssetRole).toInt()), placeholder,
                       index.data().toString(), index.data(equipmentNameRole).toString(), layout);
    }

private:
    QListWidget &grid;
    std::function<QPixmap(int)> preview;
};
}

FitnessView::FitnessView(ApiClient &client, QWidget *parent) : QWidget(parent), apiClient(client) {
    const int gap = Theme::metric("spaceMd");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *sidebar = new QScrollArea(this);
    sidebar->setFixedWidth(catalogSidebarWidth);
    sidebar->setWidgetResizable(true);
    sidebar->setFrameShape(QFrame::NoFrame);
    sidebar->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebar->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *sidebarContent = new QWidget(sidebar);
    auto *sidebarLayout = new QVBoxLayout(sidebarContent);
    sidebarLayout->setContentsMargins(0, gap, 0, gap);
    bodyParts = createCatalogSidebarList(sidebarContent, "Körperbereiche");
    bodyParts->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *all = new QListWidgetItem("Alle Körperbereiche", bodyParts);
    all->setData(Qt::UserRole, 0);
    bodyParts->setCurrentItem(all);
    bodyParts->setFixedHeight(catalogSidebarRowHeight + Theme::metric("spaceSm"));
    sidebarLayout->addWidget(bodyParts);
    sidebarLayout->addStretch();
    sidebar->setWidget(sidebarContent);
    layout->addWidget(sidebar);

    auto *separator = new QWidget(this);
    separator->setFixedWidth(Theme::metric("borderWidth"));
    separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(separator);

    auto *splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    splitter->setOpaqueResize(true);
    splitter->setChildrenCollapsible(false);
    layout->addWidget(splitter, 1);
    auto *overview = new QWidget(splitter);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(gap, gap, 0, gap);
    cardsNotice = label(overview);
    cardsNotice->setText("Fitnessübungen werden geladen …");
    overviewLayout->addWidget(cardsNotice);
    cards = new CatalogGrid(overview, "Fitnessübungen");
    cards->setLayoutMode(QListView::Batched);
    cards->setItemDelegate(new FitnessTile(*cards, [this](const int id) { return thumbnail(id); }));
    overviewLayout->addWidget(cards, 1);
    splitter->addWidget(overview);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Übungsdetails");
    detail->setMinimumWidth(280);
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *detailContent = new QWidget(detail);
    auto *detailLayout = new QVBoxLayout(detailContent);
    detailLayout->setContentsMargins(gap, gap, gap, gap);
    detailLayout->setSpacing(Theme::metric("spaceLg"));
    auto *header = new QHBoxLayout;
    detailName = label(detailContent, "fontDetailTitle", "fontWeightEmphasis");
    header->addWidget(detailName, 1);
    auto *close = new QToolButton(detailContent);
    close->setAutoRaise(true);
    close->setIcon(Icons::get(Icons::Close));
    close->setAccessibleName("Übungsdetails schließen");
    header->addWidget(close, 0, Qt::AlignTop);
    detailLayout->addLayout(header);
    detailNotice = label(detailContent);
    detailLayout->addWidget(detailNotice);
    animationLabel = label(detailContent);
    animationLabel->setAlignment(Qt::AlignCenter);
    animationLabel->setMovie(&animation);
    detailLayout->addWidget(animationLabel);
    credit = label(detailContent, "fontCaption");
    credit->setAlignment(Qt::AlignCenter);
    detailLayout->addWidget(credit);
    instructions = label(detailContent);
    detailLayout->addWidget(instructions);
    detailLayout->addStretch();
    detail->setWidget(detailContent);
    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    detail->hide();

    connect(close, &QToolButton::clicked, this, &FitnessView::closeExercise);
    connect(cards, &QListWidget::itemClicked, this, &FitnessView::openExercise);
    connect(cards, &QListWidget::itemActivated, this, &FitnessView::openExercise);
    apiClient.getFitnessCatalog(*this, [this, sidebarLayout](std::optional<FitnessCatalog> loaded) {
        if (!loaded) {
            cardsNotice->setText("Fitnessübungen konnten nicht geladen werden.");
            return;
        }
        catalog = std::move(*loaded);
        for (const int id : orderedIds(catalog.bodyParts)) {
            auto *item = new QListWidgetItem(catalog.bodyParts.value(id), bodyParts);
            item->setData(Qt::UserRole, id);
        }
        bodyParts->setFixedHeight(bodyParts->count() * catalogSidebarRowHeight + Theme::metric("spaceSm"));
        addTags(*sidebarLayout, equipment, "Ausrüstung", catalog.equipment);
        addTags(*sidebarLayout, targets, "Zielmuskel", catalog.muscles);
        addTags(*sidebarLayout, secondaryMuscles, "Sekundäre Muskeln", catalog.muscles);
        connect(bodyParts, &QListWidget::currentItemChanged, this, &FitnessView::updateFilters);
        updateFilters();
    });
}

void FitnessView::addTags(QVBoxLayout &sidebar, TagGroup &group, const QString &title,
                          const QHash<int, QString> &values) {
    group.section = new QWidget(sidebar.parentWidget());
    group.section->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *section = new QVBoxLayout(group.section);
    const int inset = Theme::metric("spaceMd");
    section->setContentsMargins(inset, 0, inset, 0);
    auto *line = new QWidget(group.section);
    line->setFixedHeight(Theme::metric("borderWidth"));
    line->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    section->addWidget(line);
    auto *heading = label(group.section, "fontBody", "fontWeightEmphasis");
    heading->setText(title);
    section->addWidget(heading);
    auto *tags = new FlowLayout;
    section->addLayout(tags);
    group.section->setStyleSheet(Theme::style(R"(
        QPushButton {
            background: ${surfaceRaised};
            color: ${textSecondary};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusSm}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:checked { background: ${stateSelected}; color: ${textPrimary}; }
        QPushButton:focus { border-color: ${borderFocus}; }
    )"));
    for (const int id : orderedIds(values)) {
        auto *tag = new QPushButton(values.value(id), group.section);
        tag->setCheckable(true);
        tag->setToolTip(tag->text());
        group.buttons.insert(id, tag);
        tags->addWidget(tag);
        connect(tag, &QPushButton::toggled, this, [this, &group, id](const bool checked) {
            if (checked) group.selected.insert(id);
            else group.selected.remove(id);
            updateFilters();
        });
    }
    sidebar.insertWidget(sidebar.count() - 1, group.section);
}

void FitnessView::updateTags(const TagGroup &group, const QSet<int> &available) {
    for (auto it = group.buttons.cbegin(); it != group.buttons.cend(); ++it) {
        it.value()->setVisible(group.selected.contains(it.key()) || available.contains(it.key()));
    }
    group.section->setVisible(!available.isEmpty() || !group.selected.isEmpty());
}

void FitnessView::updateFilters() {
    const int bodyPart = bodyParts->currentItem()->data(Qt::UserRole).toInt();
    QSet<int> availableEquipment;
    QSet<int> availableTargets;
    QSet<int> availableSecondary;
    cards->clear();
    QListWidgetItem *active = nullptr;
    for (const auto &exercise : catalog.exercises) {
        if (bodyPart != 0 && exercise.bodyPartId != bodyPart) continue;

        const bool equipmentMatches = equipment.selected.isEmpty() || equipment.selected.contains(exercise.equipmentId);
        const bool targetMatches = targets.selected.isEmpty() || targets.selected.contains(exercise.targetId);
        const bool secondaryMatches = secondaryMuscles.selected.isEmpty()
            || std::ranges::any_of(exercise.secondaryMuscleIds, [this](const int id) {
                return secondaryMuscles.selected.contains(id);
            });

        // A tag stays available if the exercise satisfies the other two tag groups.
        if (targetMatches && secondaryMatches) availableEquipment.insert(exercise.equipmentId);
        if (equipmentMatches && secondaryMatches) availableTargets.insert(exercise.targetId);
        if (equipmentMatches && targetMatches) {
            for (const int id : exercise.secondaryMuscleIds) availableSecondary.insert(id);
        }
        if (!equipmentMatches || !targetMatches || !secondaryMatches) continue;

        auto *item = new QListWidgetItem(exercise.name, cards);
        item->setToolTip(exercise.name);
        item->setData(Qt::UserRole, exercise.entityId);
        item->setData(imageAssetRole, exercise.imageAssetId);
        item->setData(equipmentNameRole, catalog.equipment.value(exercise.equipmentId));
        if (exercise.entityId == activeExerciseId) active = item;
    }
    updateTags(equipment, availableEquipment);
    updateTags(targets, availableTargets);
    updateTags(secondaryMuscles, availableSecondary);
    if (active) cards->setCurrentItem(active);
    else if (activeExerciseId != 0) closeExercise();
    cardsNotice->setText("Keine passenden Fitnessübungen.");
    cardsNotice->setVisible(cards->count() == 0);
}

void FitnessView::openExercise(const QListWidgetItem *item) {
    const int id = item->data(Qt::UserRole).toInt();
    if (id == activeExerciseId) return;
    closeExercise();
    activeExerciseId = id;
    const auto revision = detailRevision;
    detailName->setText(item->text());
    detailNotice->setText("Übungsdetails werden geladen …");
    detailNotice->show();
    detail->verticalScrollBar()->setValue(0);
    detail->show();

    apiClient.getFitnessExercise(id, *this, [this, revision](std::optional<FitnessExerciseDetails> exercise) {
        if (revision != detailRevision) return;
        if (!exercise) {
            detailNotice->setText("Übungsdetails konnten nicht geladen werden.");
            return;
        }
        QStringList steps;
        for (const auto &step : exercise->instructionSteps) {
            steps.append(QStringLiteral("%1. %2").arg(steps.size() + 1).arg(step));
        }
        instructions->setText(steps.join("\n\n"));
        instructions->setVisible(!steps.isEmpty());
        QString attribution = exercise->mediaTitle;
        const QString namePrefix = exercise->name + QStringLiteral(" · ");
        if (attribution.startsWith(namePrefix)) attribution.remove(0, namePrefix.size());
        credit->setText(attribution);
        detailNotice->setText("Animation wird geladen …");
        apiClient.getMediaAssetBytes(exercise->gifAssetId, *this, [this, revision](QByteArray data) {
            if (revision != detailRevision) return;
            animationBuffer.setData(data);
            animationBuffer.open(QIODevice::ReadOnly);
            animation.setDevice(&animationBuffer);
            animation.setFormat("gif");
            if (!animation.isValid()) {
                detailNotice->setText("Die Animation konnte nicht angezeigt werden.");
                return;
            }
            detailNotice->hide();
            animationLabel->show();
            credit->setVisible(!credit->text().isEmpty());
            animation.start();
        });
    });
}

void FitnessView::closeExercise() {
    ++detailRevision;
    activeExerciseId = 0;
    animation.stop();
    animation.setDevice(nullptr);
    animationBuffer.close();
    animationBuffer.setData({});
    animationLabel->hide();
    credit->hide();
    instructions->hide();
    detail->hide();
}

QPixmap FitnessView::thumbnail(const int assetId) {
    if (const auto *pixmap = thumbnails.object(assetId)) return *pixmap;
    if (thumbnailRequests.size() >= 8 || thumbnailRequests.contains(assetId)) return {};
    thumbnailRequests.insert(assetId);
    apiClient.getMediaThumbnail(assetId, *this, [this, assetId](const QPixmap &pixmap) {
        thumbnailRequests.remove(assetId);
        thumbnails.insert(assetId, new QPixmap(pixmap));
        cards->viewport()->update();
    });
    return {};
}
