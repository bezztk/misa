#include "DanceView.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "VideoPlayer.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>

#include <algorithm>
#include <utility>

namespace {
constexpr int thumbnailRole = Qt::UserRole + 1;
constexpr int preferredTileWidth = 176;
constexpr int genreRowHeight = 40;
using ThumbnailLookup = std::function<QPixmap(int)>;

void styleFont(QWidget &widget, const char *size, const char *weight = "fontWeightNormal") {
    auto font = widget.font();
    font.setPixelSize(Theme::metric(size));
    font.setWeight(Theme::fontWeight(weight));
    widget.setFont(font);
}

QLabel *notice(QWidget *parent) {
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    label->hide();
    return label;
}

class GenreRow final : public QStyledItemDelegate {
public:
    explicit GenreRow(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        return {list.viewport()->width(), genreRowHeight + (index.row() == 0 ? Theme::metric("spaceSm") : 0)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        const QRect row(0, option.rect.top(), list.viewport()->width(), genreRowHeight);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        if (selected) {
            painter->fillRect(row, Theme::color("stateSelected"));
        } else if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(row, Theme::color("surfaceRaised"));
        }

        const int inset = Theme::metric("spaceMd");
        auto font = option.font;
        if (selected || index.row() == 0) font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(Theme::color(selected ? "textPrimary" : "textSecondary"));
        painter->drawText(row.adjusted(inset, 0, -inset, 0), Qt::AlignVCenter | Qt::AlignLeft, index.data().toString());
        painter->restore();
    }

private:
    QListWidget &list;
};

class DanceGrid final : public QListWidget {
public:
    explicit DanceGrid(QWidget *parent) : QListWidget(parent) {
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setUniformItemSizes(true);
        setMouseTracking(true);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setFrameShape(QFrame::NoFrame);
        setMinimumWidth(145);
        setAccessibleName("Tänze");
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QListWidget::resizeEvent(event);
        const int available = qMax(1, viewport()->width() - 1);
        const int columns = qMax(1, available / preferredTileWidth);
        const int cellWidth = available / columns;
        setGridSize(QSize(cellWidth, cellWidth + Theme::metric("formActionHeight")));
    }
};

class DanceTile final : public QStyledItemDelegate {
public:
    DanceTile(QListWidget &grid, ThumbnailLookup preview)
        : QStyledItemDelegate(&grid), grid(grid), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int gap = Theme::metric("spaceMd");
        const int radius = Theme::metric("radiusMd");
        const int side = qMax(1, option.rect.width() - gap);
        const QRect square(option.rect.topLeft(), QSize(side, side));
        const QRect title(square.left(), square.bottom() + 1, side, Theme::metric("formActionHeight"));
        const QRect card = square.united(title);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const auto pixmap = preview(index.data(thumbnailRole).toInt());

        QPainterPath outline;
        outline.addRoundedRect(QRectF(card), radius, radius);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setClipPath(outline, Qt::IntersectClip);
        painter->fillRect(square, Theme::color("surfaceInput"));
        if (!pixmap.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(square, pixmap);
        }
        painter->fillRect(title, Theme::color(selected ? "stateSelected" : hovered ? "stateHover" : "surfaceInput"));
        const int inset = Theme::metric("spaceSm");
        auto font = option.font;
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightMedium"));
        painter->setFont(font);
        painter->setPen(Theme::color("textPrimary"));
        painter->drawText(title.adjusted(inset, 0, -inset, 0),
                          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, index.data().toString());
        painter->restore();

        if (selected || hovered || option.state.testFlag(QStyle::State_HasFocus)) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(Theme::color(selected || option.state.testFlag(QStyle::State_HasFocus)
                                         ? "borderFocus" : "borderControl"));
            painter->drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            painter->restore();
        }
    }

private:
    QListWidget &grid;
    ThumbnailLookup preview;
};

}

DanceView::DanceView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    const int gap = Theme::metric("spaceMd");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *sidebar = new QWidget(this);
    sidebar->setFixedWidth(196);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, gap, 0, gap);
    genres = new QListWidget(sidebar);
    genres->setAccessibleName("Tanzgenres");
    genres->setFrameShape(QFrame::NoFrame);
    genres->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    genres->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    genres->setResizeMode(QListView::Adjust);
    genres->setMouseTracking(true);
    genres->setStyleSheet(Theme::style(Theme::transparentListBackground));
    styleFont(*genres, "fontBody");
    genres->setItemDelegate(new GenreRow(*genres));
    auto *all = new QListWidgetItem("Alle Genres", genres);
    all->setData(Qt::UserRole, 0);
    genres->setCurrentItem(all);
    sidebarLayout->addWidget(genres, 1);
    genreNotice = notice(sidebar);
    sidebarLayout->addWidget(genreNotice);
    layout->addWidget(sidebar);
    auto *separator = new QWidget(this);
    separator->setFixedWidth(Theme::metric("borderWidth"));
    separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(separator);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    splitter->setOpaqueResize(true);
    layout->addWidget(splitter, 1);
    auto *overview = new QWidget(splitter);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(gap, gap, 0, gap);
    cardsNotice = notice(overview);
    overviewLayout->addWidget(cardsNotice);
    cards = new DanceGrid(overview);
    cards->setItemDelegate(new DanceTile(*cards, [this](const int id) { return thumbnail(id); }));
    overviewLayout->addWidget(cards, 1);
    splitter->addWidget(overview);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Tanzdetails");
    detail->setMinimumWidth(280);
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget(detail);
    auto *detailLayout = new QVBoxLayout(content);
    detailLayout->setContentsMargins(0, 0, 0, gap);
    detailLayout->setSpacing(Theme::metric("spaceLg"));

    auto *header = new QHBoxLayout;
    header->setContentsMargins(gap, gap, gap, 0);
    danceName = new QLabel(content);
    danceName->setTextFormat(Qt::PlainText);
    danceName->setWordWrap(true);
    styleFont(*danceName, "fontDetailTitle", "fontWeightEmphasis");
    header->addWidget(danceName, 1);
    tempoSelector = new QComboBox(content);
    tempoSelector->setAccessibleName("Tempo in BPM");
    tempoSelector->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    tempoSelector->setMinimumHeight(Theme::metric("compactFieldHeight"));
    tempoSelector->setStyleSheet(Theme::style(Theme::comboPopup));
    tempoSelector->hide();
    header->addWidget(tempoSelector);
    detailLayout->addLayout(header);
    detailNotice = notice(content);
    detailNotice->setContentsMargins(gap, 0, gap, 0);
    detailLayout->addWidget(detailNotice);
    const auto addCamera = [this, content, detailLayout, gap](CameraPanel &camera, const QString &title) {
        camera.cameraTitle = title;
        camera.section = new QWidget(content);
        auto *cameraLayout = new QVBoxLayout(camera.section);
        cameraLayout->setContentsMargins(0, 0, 0, 0);
        cameraLayout->setSpacing(Theme::metric("spaceXs"));
        auto *cameraHeader = new QHBoxLayout;
        cameraHeader->setContentsMargins(gap, 0, gap, 0);
        auto *label = new QLabel(title, camera.section);
        label->setWordWrap(true);
        styleFont(*label, "fontBody", "fontWeightMedium");
        cameraHeader->addWidget(label, 1);
        auto *open = new QToolButton(camera.section);
        open->setAutoRaise(true);
        open->setIcon(Icons::get(Icons::Open));
        open->setIconSize(Theme::iconSize("iconStandard"));
        open->setText("Im Tab öffnen");
        open->setAccessibleName(QStringLiteral("%1 im Tab öffnen").arg(title));
        open->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        cameraHeader->addWidget(open);
        cameraLayout->addLayout(cameraHeader);
        camera.player = new VideoPlayer(camera.section);
        cameraLayout->addWidget(camera.player);
        detailLayout->addWidget(camera.section);
        connect(open, &QToolButton::clicked, this, [this, &camera] {
            emit videoRequested(camera.assetId, camera.tabTitle);
        });
    };
    addCamera(frontCamera, "Vorderansicht – Kamera 1");
    addCamera(sideCamera, "Seitenansicht – Kamera 2");
    detailLayout->addStretch();
    detail->setWidget(content);
    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    detail->hide();

    connect(tempoSelector, &QComboBox::currentIndexChanged, this, &DanceView::showTempo);
    connect(genres, &QListWidget::currentItemChanged, this, &DanceView::loadCards);
    const auto open = [this](QListWidgetItem *item) { openDetails(*item); };
    connect(cards, &QListWidget::itemClicked, this, open);
    connect(cards, &QListWidget::itemActivated, this, open);

    apiClient.getDanceGenres(*this, [this](std::optional<std::vector<DanceGenre>> result) {
        if (!result) {
            genreNotice->setText("Tanzgenres konnten nicht geladen werden.");
            genreNotice->show();
            return;
        }
        for (const auto &genre : *result) {
            auto *item = new QListWidgetItem(genre.name, genres);
            item->setData(Qt::UserRole, genre.id);
        }
    });
    loadCards();
}

void DanceView::loadCards() {
    closeDetails();
    cards->clear();
    cardsNotice->setText("Tänze werden geladen …");
    cardsNotice->show();
    const auto *selected = genres->currentItem();
    const int genreId = selected ? selected->data(Qt::UserRole).toInt() : 0;
    apiClient.getDanceCards(genreId, *this, [this, revision = ++cardsRevision](std::optional<std::vector<DanceCard>> result) {
        if (revision != cardsRevision) return;
        if (!result || result->empty()) {
            cardsNotice->setText(result ? "Keine Tänze vorhanden." : "Tänze konnten nicht geladen werden.");
            return;
        }
        cardsNotice->hide();
        for (const auto &card : *result) {
            auto *item = new QListWidgetItem(card.name, cards);
            item->setData(Qt::UserRole, card.entityId);
            item->setData(thumbnailRole, card.thumbnailAssetId);
        }
    });
}

void DanceView::openDetails(const QListWidgetItem &card) {
    const int entityId = card.data(Qt::UserRole).toInt();
    if (activeDanceEntityId == entityId) return;
    activeDanceEntityId = entityId;
    showTempo(-1);
    tempos.clear();
    {
        const QSignalBlocker blocked(tempoSelector);
        tempoSelector->clear();
    }
    tempoSelector->hide();
    danceName->setText(card.text());
    detailNotice->setText("Tanzdetails werden geladen …");
    detailNotice->show();
    if (detail->isHidden()) {
        detail->show();
        const int width = detailWidth > 0 ? detailWidth : splitter->width() / 2;
        splitter->setSizes({splitter->width() - width, width});
    }
    detail->verticalScrollBar()->setValue(0);
    apiClient.getDanceDetails(entityId, *this,
        [this, revision = ++detailRevision](std::optional<DanceDetails> result) {
            if (revision != detailRevision) return;
            if (!result) {
                activeDanceEntityId = 0;
                detailNotice->setText("Tanzdetails konnten nicht geladen werden.");
                return;
            }
            danceName->setText(result->name);
            tempos = std::move(result->tempos);
            if (tempos.empty()) {
                detailNotice->setText("Für diesen Tanz sind keine Videos vorhanden.");
                return;
            }
            detailNotice->hide();
            std::ranges::sort(tempos, {}, &DanceTempo::bpm);
            if (tempos.size() > 1) {
                const QSignalBlocker blocked(tempoSelector);
                for (const auto &tempo : tempos) {
                    tempoSelector->addItem(QStringLiteral("%1 BPM").arg(tempo.bpm));
                }
                tempoSelector->show();
            }
            showTempo(0);
        });
}

void DanceView::closeDetails() {
    ++detailRevision;
    activeDanceEntityId = 0;
    showTempo(-1);
    tempos.clear();
    if (!detail->isHidden()) detailWidth = splitter->sizes().at(1);
    detail->hide();
}

void DanceView::showTempo(const int index) {
    const DanceVideo *front = nullptr;
    const DanceVideo *side = nullptr;
    QString tabTitle = danceName->text();
    if (index >= 0 && index < static_cast<int>(tempos.size())) {
        const auto &tempo = tempos[index];
        if (tempos.size() > 1) tabTitle += QStringLiteral(" · %1 BPM").arg(tempo.bpm);
        for (const auto &video : tempo.videos) {
            if (video.camera == "c01") front = &video;
            else if (video.camera == "c02") side = &video;
        }
    }
    const auto setVideo = [&tabTitle](CameraPanel &camera, const DanceVideo *video) {
        if (video) {
            camera.assetId = video->assetId;
            camera.tabTitle = tabTitle + QStringLiteral(" · ") + camera.cameraTitle;
            camera.player->setSource(ApiClient::mediaAssetUrl(video->assetId), camera.cameraTitle, {}, video->size);
        } else {
            camera.assetId = 0;
            camera.tabTitle.clear();
            camera.player->setSource({});
        }
        camera.section->setVisible(video != nullptr);
    };
    setVideo(frontCamera, front);
    setVideo(sideCamera, side);
}

QPixmap DanceView::thumbnail(const int assetId) {
    if (assetId == 0) return {};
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
