#include "FitnessView.h"

#include "../api/ApiClient.h"
#include "CatalogWidgets.h"
#include "CoverCard.h"
#include "ExpansionButton.h"
#include "FitnessLabels.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int fitnessSidebarWidth = 250;
constexpr int minCardWidth = 220;
constexpr int maxCardWidth = 260;
constexpr int animationSize = 300;
constexpr int imageAssetRole = Qt::UserRole + 1;
constexpr int equipmentNameRole = Qt::UserRole + 2;
constexpr int targetNameRole = Qt::UserRole + 3;
constexpr int secondaryNamesRole = Qt::UserRole + 4;
constexpr int metadataTextFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextWrapAnywhere;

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

QFont cardMetadataFont(QFont font) {
    font.setPixelSize(Theme::metric("fontCaption"));
    font.setWeight(Theme::fontWeight("fontWeightNormal"));
    return font;
}

QStringList cardMetadata(const QModelIndex &index) {
    return {
        index.data(targetNameRole).toString(),
        index.data(secondaryNamesRole).toString(),
    };
}

int metadataTextHeight(const QFontMetrics &metrics, const int width, const QString &text) {
    return metrics.boundingRect(QRect(0, 0, qMax(1, width), 0), metadataTextFlags, text).height();
}

QFont cardTitleFont(QFont font) {
    font.setPixelSize(Theme::metric("fontBody"));
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    return font;
}

class FitnessGrid final : public CatalogGrid {
public:
    explicit FitnessGrid(QWidget *parent) : CatalogGrid(parent, "Fitnessübungen") {}

protected:
    QSize gridSizeForWidth(const int available) const override {
        const int gap = Theme::metric("spaceMd");
        const int columns = qMax(1, available / (minCardWidth + gap));
        const int cellWidth = qMin(maxCardWidth + gap, available / columns);
        const int side = qMax(1, cellWidth - gap);
        const int inset = Theme::metric("spaceSm");
        const int textWidth = side - 2 * inset;
        const int spacing = Theme::metric("spaceXs");
        const QFontMetrics metrics(cardMetadataFont(font()));

        int tallest = 0;
        for (int row = 0; row < count(); ++row) {
            int height = 0;
            for (const auto &text : cardMetadata(model()->index(row, 0))) {
                height += metadataTextHeight(metrics, textWidth, text) + spacing;
            }
            tallest = qMax(tallest, height);
        }
        const int titleHeight = QFontMetrics(cardTitleFont(font())).height();
        return {cellWidth, side + 2 * inset + titleHeight + tallest + gap};
    }
};

class FitnessTile final : public QStyledItemDelegate {
public:
    FitnessTile(QListWidget &grid, std::function<QPixmap(int)> preview)
        : QStyledItemDelegate(&grid), grid(grid), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int gap = Theme::metric("spaceMd");
        const int inset = Theme::metric("spaceSm");
        const int spacing = Theme::metric("spaceXs");
        const QRect card = option.rect.adjusted(0, 0, -gap, -gap);
        if (card.isEmpty()) return;
        const QRect image(card.topLeft(), QSize(card.width(), card.width()));
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const auto pixmap = preview(index.data(imageAssetRole).toInt());
        static const auto placeholder = Icons::get(Icons::Images);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath outline;
        const int radius = Theme::metric("radiusSm");
        outline.addRoundedRect(card, radius, radius);
        painter->setClipPath(outline, Qt::IntersectClip);
        painter->fillRect(card, Theme::color(selected ? "stateSelected" : hovered ? "stateHover" : "surfaceRaised"));
        painter->fillRect(image, Theme::color("surfaceInput"));
        if (pixmap.isNull()) {
            placeholder.paint(painter, QRect(image.center() - QPoint(16, 16), QSize(32, 32)));
        } else {
            painter->drawPixmap(image, pixmap);
        }

        painter->setFont(cardMetadataFont(option.font));
        const QFontMetrics chipMetrics(painter->font());
        const QString equipment = index.data(equipmentNameRole).toString();
        const int chipWidth = qMin(chipMetrics.horizontalAdvance(equipment) + 2 * inset, image.width() - 2 * inset);
        if (chipWidth > 2 * inset && !equipment.isEmpty()) {
            const QRect chip(image.right() + 1 - inset - chipWidth, image.top() + inset,
                             chipWidth, chipMetrics.height() + 2 * spacing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::color("surfaceRaised"));
            painter->drawRoundedRect(chip, radius, radius);
            painter->setPen(Theme::color("textPrimary"));
            painter->drawText(chip, Qt::AlignCenter, chipMetrics.elidedText(equipment, Qt::ElideRight, chipWidth - 2 * inset));
        }

        const int left = card.left() + inset;
        const int width = qMax(1, card.width() - 2 * inset);
        int y = image.bottom() + 1 + inset;
        painter->setFont(cardTitleFont(option.font));
        painter->setPen(Theme::color("textPrimary"));
        const int titleHeight = QFontMetrics(painter->font()).height();
        paintCoverCardTitle(*painter, QRect(left, y, width, titleHeight), index.data().toString(), false);
        y += titleHeight + spacing;

        painter->setFont(cardMetadataFont(option.font));
        painter->setPen(Theme::color("accent"));
        const QFontMetrics metrics(painter->font());
        for (const auto &text : cardMetadata(index)) {
            const int height = metadataTextHeight(metrics, width, text);
            painter->drawText(QRect(left, y, width, height), metadataTextFlags, text);
            y += height + spacing;
            painter->setPen(Theme::color("textSecondary"));
        }
        painter->restore();
    }

private:
    QListWidget &grid;
    std::function<QPixmap(int)> preview;
};

class FitnessAnimation final : public QWidget {
public:
    FitnessAnimation(QMovie &movie, QWidget *parent) : QWidget(parent), movie(movie) {
        QSizePolicy sizing(QSizePolicy::Ignored, QSizePolicy::Preferred);
        sizing.setHeightForWidth(true);
        setSizePolicy(sizing);
        setAccessibleName("Übungsanimation");
        connect(&movie, &QMovie::frameChanged, this, [this] { update(); });
    }

    QSize sizeHint() const override { return {animationSize, animationSize}; }
    int heightForWidth(const int width) const override { return qMin(animationSize, width); }

protected:
    void paintEvent(QPaintEvent *) override {
        const auto frame = movie.currentPixmap();
        if (frame.isNull()) return;
        const QSize available = size().boundedTo(QSize(animationSize, animationSize));
        QRect target(QPoint(), frame.size().scaled(available, Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(target, frame);
    }

private:
    QMovie &movie;
};
}

FitnessView::FitnessView(ApiClient &client, QWidget *parent) : QWidget(parent), apiClient(client) {
    const int gap = Theme::metric("spaceMd");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *sidebar = new QScrollArea(this);
    sidebar->setFixedWidth(fitnessSidebarWidth);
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
    overviewLayout->setContentsMargins(gap, gap, gap, gap);
    overviewLayout->setSpacing(Theme::metric("spaceXs"));
    auto *searchRow = new QHBoxLayout;
    search = addSearchField(*searchRow, "Übungen nach Namen suchen");
    overviewLayout->addLayout(searchRow);

    auto *catalogInfo = new QHBoxLayout;
    exerciseCount = label(overview, "fontCaption");
    exerciseCount->setStyleSheet(Theme::style("color: ${textSecondary};"));
    exerciseCount->hide();
    catalogInfo->addWidget(exerciseCount, 1);
    auto *catalogCredit = label(overview, "fontCaption");
    catalogCredit->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    catalogCredit->setTextFormat(Qt::RichText);
    catalogCredit->setOpenExternalLinks(true);
    catalogCredit->setText(QStringLiteral(
        "<a style=\"color: %1;\" href=\"https://gymvisual.com/\">© Gym visual</a>")
        .arg(Theme::color("textSecondary").name()));
    catalogInfo->addWidget(catalogCredit);
    overviewLayout->addLayout(catalogInfo);

    cardsNotice = label(overview);
    cardsNotice->setText("Fitnessübungen werden geladen …");
    overviewLayout->addWidget(cardsNotice);
    cards = new FitnessGrid(overview);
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
    detailName = label(detailContent, "fontDetailTitle", "fontWeightEmphasis");
    detailLayout->addWidget(detailName);
    detailNotice = label(detailContent);
    detailLayout->addWidget(detailNotice);

    detailFacts = new QWidget(detailContent);
    auto *facts = new QVBoxLayout(detailFacts);
    facts->setContentsMargins(0, 0, 0, 0);
    facts->setSpacing(Theme::metric("spaceXs"));
    detailTarget = label(detailFacts, "fontBody", "fontWeightEmphasis");
    detailTarget->setStyleSheet(Theme::style("color: ${accent};"));
    facts->addWidget(detailTarget);
    detailMuscleGroup = label(detailFacts, "fontCaption");
    detailSecondary = label(detailFacts, "fontCaption");
    for (auto *muscle : {detailMuscleGroup, detailSecondary}) {
        muscle->setStyleSheet(Theme::style("color: ${textSecondary};"));
        facts->addWidget(muscle);
    }
    detailEquipment = label(detailFacts, "fontCaption");
    detailEquipment->setStyleSheet(Theme::style(R"(
        background: ${surfaceRaised};
        color: ${textPrimary};
        border-radius: ${radiusSm}px;
        padding: ${spaceXs}px ${spaceSm}px;
    )"));
    facts->addSpacing(Theme::metric("spaceXs"));
    facts->addWidget(detailEquipment, 0, Qt::AlignLeft);
    detailLayout->addWidget(detailFacts);
    animationPreview = new FitnessAnimation(animation, detailContent);
    detailLayout->addWidget(animationPreview);

    instructionSection = new QWidget(detailContent);
    auto *instructionLayout = new QVBoxLayout(instructionSection);
    instructionLayout->setContentsMargins(0, 0, 0, 0);
    instructionLayout->setSpacing(Theme::metric("spaceSm"));
    auto *instructionHeading = label(instructionSection, "fontTitle", "fontWeightEmphasis");
    instructionHeading->setText("Übungsanleitung");
    instructionLayout->addWidget(instructionHeading);

    instructions = label(instructionSection);
    auto instructionFont = instructions->font();
    instructionFont.setPixelSize(Theme::metric("fontBody") + 2);
    instructions->setFont(instructionFont);
    instructions->setTextFormat(Qt::RichText);
    instructions->setTextInteractionFlags(Qt::TextSelectableByMouse);
    instructionLayout->addWidget(instructions);
    detailLayout->addWidget(instructionSection);
    detailLayout->addStretch();
    detail->setWidget(detailContent);
    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    detail->hide();

    auto *close = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    close->setContext(Qt::WidgetWithChildrenShortcut);
    connect(close, &QShortcut::activated, this, &FitnessView::closeExercise);
    connect(cards, &QListWidget::itemClicked, this, &FitnessView::openExercise);
    connect(cards, &QListWidget::itemActivated, this, &FitnessView::openExercise);
    apiClient.getFitnessCatalog(*this, [this, sidebarLayout](std::optional<FitnessCatalog> loaded) {
        if (!loaded) {
            cardsNotice->setText("Fitnessübungen konnten nicht geladen werden.");
            return;
        }
        catalog = std::move(*loaded);
        for (auto *values : {&catalog.bodyParts, &catalog.equipment, &catalog.muscles}) {
            for (QString &name : *values) name = fitnessDisplayName(name);
        }
        for (const int id : orderedIds(catalog.bodyParts)) {
            auto *item = new QListWidgetItem(catalog.bodyParts.value(id), bodyParts);
            item->setData(Qt::UserRole, id);
        }
        bodyParts->setFixedHeight(bodyParts->count() * catalogSidebarRowHeight + Theme::metric("spaceSm"));
        addTags(*sidebarLayout, equipment, "Ausrüstung", catalog.equipment);
        addTags(*sidebarLayout, targets, "Zielmuskel", catalog.muscles);
        addTags(*sidebarLayout, secondaryMuscles, "Sekundäre Muskeln", catalog.muscles);
        connect(bodyParts, &QListWidget::currentItemChanged, this, &FitnessView::updateFilters);
        connect(search, &QLineEdit::textChanged, this, &FitnessView::updateFilters);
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
    auto *header = new QHBoxLayout;
    auto *expand = new ExpansionButton(title, true, group.section);
    header->addWidget(expand);
    auto *heading = label(group.section, "fontBody", "fontWeightEmphasis");
    heading->setText(title);
    header->addWidget(heading, 1);
    group.activeCount = label(group.section, "fontCaption");
    group.activeCount->setStyleSheet(Theme::style("color: ${accent};"));
    group.activeCount->hide();
    header->addWidget(group.activeCount);
    section->addLayout(header);
    auto *tagContainer = new QWidget(group.section);
    auto *tags = new FlowLayout(tagContainer);
    section->addWidget(tagContainer);
    connect(expand, &ExpansionButton::toggled, tagContainer, &QWidget::setVisible);
    group.section->setStyleSheet(Theme::style(R"(
        QPushButton {
            background: ${surfaceRaised};
            color: ${textSecondary};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusSm}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:checked {
            background: ${accent};
            color: ${textOnAction};
            border-color: ${accent};
            font-weight: 600;
        }
        QPushButton:focus { border-color: ${borderFocus}; }
    )"));
    for (const int id : orderedIds(values)) {
        auto *tag = new QPushButton(values.value(id), tagContainer);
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
    group.activeCount->setText(QStringLiteral("%1 aktiv").arg(group.selected.size()));
    group.activeCount->setVisible(!group.selected.isEmpty());
    group.section->setVisible(!available.isEmpty() || !group.selected.isEmpty());
}

void FitnessView::updateFilters() {
    const int bodyPart = bodyParts->currentItem()->data(Qt::UserRole).toInt();
    const QString query = search->text().trimmed();
    int total = 0;
    QSet<int> availableEquipment;
    QSet<int> availableTargets;
    QSet<int> availableSecondary;
    cards->clear();
    QListWidgetItem *active = nullptr;
    for (const auto &exercise : catalog.exercises) {
        if (bodyPart != 0 && exercise.bodyPartId != bodyPart) continue;
        ++total;
        if (!exercise.name.contains(query, Qt::CaseInsensitive)) continue;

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
        item->setData(targetNameRole, catalog.muscles.value(exercise.targetId));
        QStringList secondary;
        for (const int id : exercise.secondaryMuscleIds) secondary.append(catalog.muscles.value(id));
        std::sort(secondary.begin(), secondary.end(), [](const QString &left, const QString &right) {
            return QString::localeAwareCompare(left, right) < 0;
        });
        item->setData(secondaryNamesRole, secondary.isEmpty() ? QStringLiteral("–") : secondary.join(", "));
        if (exercise.entityId == activeExerciseId) active = item;
    }
    updateTags(equipment, availableEquipment);
    updateTags(targets, availableTargets);
    updateTags(secondaryMuscles, availableSecondary);
    cards->updateGridSize();
    if (active) cards->setCurrentItem(active);
    else if (activeExerciseId != 0) closeExercise();
    const int shown = cards->count();
    const auto &locale = germanUiLocale();
    exerciseCount->setText(shown == total
        ? (shown == 1 ? QStringLiteral("1 Übung") : QStringLiteral("%1 Übungen").arg(locale.toString(shown)))
        : QStringLiteral("%1 von %2 Übungen").arg(locale.toString(shown), locale.toString(total)));
    exerciseCount->show();
    cardsNotice->setText("Keine passenden Fitnessübungen.");
    cardsNotice->setVisible(shown == 0);
}

void FitnessView::openExercise(const QListWidgetItem *item) {
    const int id = item->data(Qt::UserRole).toInt();
    if (id == activeExerciseId) return;
    closeExercise();
    activeExerciseId = id;
    const auto revision = detailRevision;
    detailName->setText(item->text());
    detailTarget->setText(QStringLiteral("Zielmuskel · %1").arg(item->data(targetNameRole).toString()));
    detailSecondary->setText(QStringLiteral("Sekundäre Muskeln · %1").arg(item->data(secondaryNamesRole).toString()));
    detailEquipment->setText(QStringLiteral("Ausrüstung · %1").arg(item->data(equipmentNameRole).toString()));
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
        detailMuscleGroup->setText(QStringLiteral("Unterstützende Muskelgruppe · %1")
            .arg(catalog.muscles.value(exercise->muscleGroupId)));
        detailFacts->show();
        QString steps = QStringLiteral("<ol style=\"margin: 0; -qt-list-indent: 1;\">");
        for (const auto &step : exercise->instructionSteps) {
            steps += QStringLiteral("<li style=\"line-height: 135%; margin-bottom: %1px;\">%2</li>")
                .arg(Theme::metric("spaceSm")).arg(step.toHtmlEscaped());
        }
        instructions->setText(steps + QStringLiteral("</ol>"));
        instructionSection->setVisible(!exercise->instructionSteps.isEmpty());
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
            animationPreview->show();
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
    animationPreview->hide();
    detailFacts->hide();
    instructionSection->hide();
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
