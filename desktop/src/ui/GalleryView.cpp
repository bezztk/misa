#include "GalleryView.h"

#include "../api/ApiClient.h"
#include "ArtworkDialog.h"
#include "CatalogWidgets.h"
#include "CoverCard.h"
#include "DialogUtils.h"
#include "EntityContextMenu.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "SidebarNavigation.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace {
constexpr int mediaAssetEntityTypeId = 29;
constexpr int mediaPreviewSize = 240;
constexpr QSize galleryIconPreview{128, 128};
constexpr int maxThumbnailRequests = 8;
constexpr int favoriteSize = 20;

constexpr int filterEntryId(const MediaAssetFilter filter) {
    return -1 - static_cast<int>(filter);
}

class AssetImportDialog final : public QDialog {
public:
    using QDialog::QDialog;
    bool importing = false;

    void reject() override {
        if (!importing) QDialog::reject();
    }
};

QUrl webSource(const QString &text) {
    const QUrl url(text.trimmed(), QUrl::StrictMode);
    return url.isValid() && !url.host().isEmpty() && (url.scheme() == "https" || url.scheme() == "http")
        ? url : QUrl{};
}

QString durationText(const qint64 milliseconds) {
    const auto seconds = milliseconds / 1000;
    const auto minutes = seconds / 60;
    const QString time = QString("%1:%2").arg(minutes % 60, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    return minutes >= 60 ? QString::number(minutes / 60) + ":" + time : time;
}

int cardInfoHeight() {
    return Theme::metric("fontBody") + Theme::metric("fontCaption") + Theme::metric("spaceXl");
}

QRect cardBounds(const QRect &slot) {
    const int gap = Theme::metric("spaceSm");
    return slot.adjusted(gap / 2, 0, -(gap - gap / 2), -gap);
}

QRect thumbnailBounds(const QRect &slot) {
    const QRect card = cardBounds(slot);
    return QRect(card.topLeft(), QSize(card.width(), card.width()));
}

QRect footerBounds(const QRect &slot) {
    const QRect thumbnail = thumbnailBounds(slot);
    return {thumbnail.left(), thumbnail.bottom() + 1, thumbnail.width(), cardInfoHeight()};
}

QRect titleBounds(const QRect &footer, const bool favorite) {
    const int inset = Theme::metric("spaceMd");
    const int lineHeight = Theme::metric("fontBody") + Theme::metric("spaceXs");
    QRect title(footer.left() + inset, footer.top() + (footer.height() - 2 * lineHeight) / 2,
                footer.width() - 2 * inset, lineHeight);
    if (favorite) title.setRight(title.right() + 1 - inset - favoriteSize);
    return title;
}

QRect openArea(const QRect &thumbnail, const bool video) {
    if (!video) return thumbnail;
    QRect area(QPoint(), QSize(96, 62));
    area.moveCenter(thumbnail.center());
    return area.intersected(thumbnail);
}

void paintBadge(QPainter &painter, const QRect &bounds, const QIcon &icon, const int inset) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::color("mediaScrim"));
    painter.drawRoundedRect(bounds, 4, 4);
    icon.paint(&painter, bounds.adjusted(inset, inset, -inset, -inset));
}

}

class GalleryTileDelegate final : public QStyledItemDelegate {
public:
    GalleryTileDelegate(GalleryView &view, QListWidget &grid)
        : QStyledItemDelegate(&grid), view(view), hover(*this, [&grid] { grid.viewport()->update(); }) {}

    void setHovered(const QModelIndex &index) {
        if (index == hovered && index.isValid()) {
            if (!active) hover.animate(true);
            active = true;
        } else if (index.isValid()) {
            hovered = index;
            hover.reset();
            hover.animate(true);
            active = true;
        } else if (active) {
            active = false;
            hover.animate(false);
        }
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const MediaAsset &asset = view.assets[index.row()];
        const bool icon = view.activeFilter == MediaAssetFilter::Icons;
        const QRect card = cardBounds(option.rect);
        const QRect thumbnail = thumbnailBounds(option.rect);
        if (thumbnail.isEmpty()) return;
        const QPixmap preview = view.thumbnail(asset);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool focused = option.state.testFlag(QStyle::State_HasFocus);
        const bool hoveredCard = option.state.testFlag(QStyle::State_MouseOver);
        const int radius = Theme::metric("radiusMd");
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath outline;
        outline.addRoundedRect(card, radius, radius);
        painter->setClipPath(outline, Qt::IntersectClip);
        painter->fillRect(card, Theme::color(selected ? "stateSelected" : hoveredCard ? "stateHover" : "surfaceRaised"));
        painter->fillRect(thumbnail, Theme::color("surfaceInput"));
        if (!preview.isNull()) {
            if (icon) {
                QRect target(QPoint(), preview.size().scaled(
                    thumbnail.size().boundedTo(galleryIconPreview), Qt::KeepAspectRatio));
                target.moveCenter(thumbnail.center());
                painter->drawPixmap(target, preview, preview.rect());
            } else {
                const QRect source = mediaImageCrop(preview, thumbnail.size());
                painter->drawPixmap(thumbnail, preview, source);
                if (!asset.isVideo() && index == hovered) {
                    hover.paint(*painter, preview, source, thumbnail, painter->device()->devicePixelRatioF());
                }
            }
        }
        if (asset.isVideo()) {
            static const QIcon play = Icons::get(Icons::Play);
            QRect playRect(QPoint(), QSize(38, 38));
            playRect.moveCenter(thumbnail.center());
            paintBadge(*painter, playRect, play, 10);
            const QString duration = durationText(asset.durationMs);
            const int gap = Theme::metric("spaceXs");
            const int height = option.fontMetrics.height() + 2 * gap;
            const int width = option.fontMetrics.horizontalAdvance(duration) + 2 * gap;
            const QRect time(thumbnail.right() - gap - width + 1, thumbnail.bottom() - gap - height + 1,
                             width, height);
            painter->setBrush(Theme::color("mediaScrim"));
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(time, 4, 4);
            painter->setPen(Theme::color("textPrimary"));
            painter->drawText(time, Qt::AlignCenter, duration);
        }
        paintDetails(*painter, option.font, asset, footerBounds(option.rect));
        painter->restore();

        if (selected || focused) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(Theme::color(focused ? "borderFocus" : "borderControl"),
                                 Theme::metric("borderWidth")));
            painter->drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            painter->restore();
        }
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return static_cast<const QListWidget *>(parent())->gridSize();
    }

private:
    void paintDetails(QPainter &painter, QFont font, const MediaAsset &asset, const QRect &footer) const {
        const int inset = Theme::metric("spaceMd");
        const QRect titleRow = titleBounds(footer, asset.favorite);
        if (asset.favorite) {
            static const QIcon favorite = Icons::get(Icons::Like);
            const QRect icon(footer.right() + 1 - inset - favoriteSize, footer.center().y() - favoriteSize / 2,
                             favoriteSize, favoriteSize);
            favorite.paint(&painter, icon);
        }

        QRect title = titleRow;
        const bool linked = !webSource(asset.sourceUrl).isEmpty();
        if (linked) {
            static const QIcon open = Icons::get(Icons::Open, Theme::color("accent"));
            const int size = Theme::metric("iconStandard");
            const QRect icon(title.right() + 1 - size, title.top() + (title.height() - size) / 2, size, size);
            open.paint(&painter, icon);
            title.setRight(icon.left() - Theme::metric("spaceXs") - 1);
        }
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter.setFont(font);
        painter.setPen(Theme::color(linked ? "accent" : "textPrimary"));
        painter.drawText(title, coverCardTextFlags,
                         QFontMetrics(font).elidedText(asset.displayName(), Qt::ElideRight, title.width()));

        font.setPixelSize(Theme::metric("fontCaption"));
        font.setWeight(QFont::Normal);
        painter.setFont(font);
        painter.setPen(Theme::color("textSecondary"));
        const QRect dateRow = titleRow.translated(0, titleRow.height());
        const QDate date = view.activeFilter == MediaAssetFilter::BodyProgress
            ? QDate::fromString(asset.progressAt.left(10), Qt::ISODate) : asset.addedDate;
        painter.drawText(dateRow, coverCardTextFlags, germanUiLocale().toString(date, "dd.MM.yyyy"));
        if (asset.isGif()) painter.drawText(dateRow, Qt::AlignRight | Qt::AlignVCenter, "GIF");
    }

    GalleryView &view;
    mutable ImageExpandHover hover;
    QPersistentModelIndex hovered;
    bool active = false;
};

GalleryView::GalleryView(ApiClient &apiClient, QWidget *parent, const bool bodyProgressOnly)
    : ViewTemplate(bodyProgressOnly ? QString{} : QStringLiteral("Medien nach Namen suchen"), {}, parent),
      apiClient(apiClient) {
    const int gap = Theme::metric("spaceSm");
    auto *filters = new QWidget(this);
    auto *filterLayout = new QVBoxLayout(filters);
    filterLayout->setContentsMargins(0, 0, 0, 0);
    filterLayout->setSpacing(Theme::metric("spaceXs"));
    auto *artistLabel = new QLabel("Künstler", filters);
    filterLayout->addWidget(artistLabel);
    artworkArtist = addFilterComboBox(*filterLayout, "Kunstwerke nach Künstler filtern");
    artworkArtist->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    artworkArtist->setMinimumContentsLength(12);
    artistLabel->setBuddy(artworkArtist);
    artworkArtist->addItem("Alle Künstler", 0);

    if (bodyProgressOnly) {
        activeFilter = MediaAssetFilter::BodyProgress;
        filters->hide();
    } else {
        navigation = new SidebarNavigation("Galerie-Navigation", this);
        renderNavigation();
        addSidebar(navigation);
        connect(navigation, &SidebarNavigation::entryChanged, this, [this](const int id) {
            if (id < 0) {
                selectFilter(static_cast<MediaAssetFilter>(-1 - id));
            } else if (const auto album = std::ranges::find(albums, id, &MediaAlbum::id); album != albums.end()) {
                selectFilter(album->systemKey == "icons" ? MediaAssetFilter::Icons : MediaAssetFilter::Album, id);
            }
        });
        connect(navigation, &SidebarNavigation::entryMenuRequested, this, [this](const int id, const QPoint &position) {
            if (const auto album = std::ranges::find(albums, id, &MediaAlbum::id);
                album != albums.end() && !album->isSystem) {
                showAlbumMenu(id, album->name, position);
            }
        });
        addFilterPanel(filters);
        setFilterPanelAvailable(false);
        addToolbarAction({"Medium hinzufügen", [this] { importMedia(); }, Icons::get(Icons::Add)});
        addToolbarAction({"Kunstwerk hinzufügen", [this] { addArtwork(); }, Icons::get(Icons::Add)});
        addToolbarAction({"Icon hinzufügen", [this] { importIcon(); }, Icons::get(Icons::Images)});
        addToolbarAction({"Album erstellen", [this] { createAlbum(); }, Icons::get(Icons::Folder)});
    }
    searchDelay = new QTimer(this);
    searchDelay->setSingleShot(true);
    searchDelay->setInterval(250);
    connect(this, &ViewTemplate::searchTextChanged, searchDelay, qOverload<>(&QTimer::start));
    connect(searchDelay, &QTimer::timeout, this, &GalleryView::resetMedia);
    connect(artworkArtist, &QComboBox::currentIndexChanged, this, &GalleryView::resetMedia);
    connect(&apiClient, &ApiClient::personsChanged, this, [this] {
        if (activeFilter == MediaAssetFilter::Artworks) loadArtworkArtists();
    });

    auto *content = new QWidget(this);
    auto *mediaLayout = new QVBoxLayout(content);
    const int outerInset = bodyProgressOnly ? gap : 0;
    mediaLayout->setContentsMargins(outerInset, outerInset, 0, 0);
    if (bodyProgressOnly) {
        bodyProgressImport = new QPushButton(Icons::get(Icons::Add), "Bild oder Video hinzufügen", content);
        mediaLayout->addWidget(bodyProgressImport, 0, Qt::AlignLeft);
        connect(bodyProgressImport, &QPushButton::clicked, this, &GalleryView::importMedia);
    }
    notice = new QLabel(content);
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    mediaLayout->addWidget(notice, 1);

    grid = new CenteredCardGrid(content, !bodyProgressOnly);
    const int slot = mediaPreviewSize + gap;
    grid->setGridSize(QSize(slot, slot + cardInfoHeight()));
    grid->setAccessibleName("Galerie-Medien");
    grid->setViewMode(QListView::IconMode);
    grid->setFlow(QListView::LeftToRight);
    grid->setWrapping(true);
    grid->setResizeMode(QListView::Adjust);
    grid->setLayoutMode(QListView::Batched);
    grid->setMovement(QListView::Static);
    grid->setUniformItemSizes(true);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setContextMenuPolicy(Qt::CustomContextMenu);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setFrameShape(QFrame::NoFrame);
    grid->setStyleSheet(Theme::style(Theme::transparentListBackground));
    grid->viewport()->setAutoFillBackground(false);
    content->setMinimumWidth(slot + outerInset + grid->verticalScrollBar()->sizeHint().width() + 1);
    grid->viewport()->setMouseTracking(true);
    grid->viewport()->installEventFilter(this);
    grid->installEventFilter(this);
    tiles = new GalleryTileDelegate(*this, *grid);
    grid->setItemDelegate(tiles);
    mediaLayout->addWidget(grid, 1);
    addContentWidget(content, grid);

    connect(grid, &QListWidget::customContextMenuRequested, this, &GalleryView::showMediaMenu);
    connect(grid, &QListWidget::doubleClicked, this, [this](const QModelIndex &index) {
        const QPoint point = grid->viewport()->mapFromGlobal(QCursor::pos());
        if (sourceAt(index, point).isEmpty()) openMedia(index);
    });
    connect(grid, &QListWidget::clicked, this, [this](const QModelIndex &index) {
        if (!index.isValid() || QApplication::keyboardModifiers() != Qt::NoModifier) return;
        const QPoint point = grid->viewport()->mapFromGlobal(QCursor::pos());
        if (const QUrl source = sourceAt(index, point); !source.isEmpty()) {
            QDesktopServices::openUrl(source);
        } else if (activeFilter != MediaAssetFilter::Icons
            && openArea(thumbnailBounds(grid->visualRect(index)), assets[index.row()].isVideo()).contains(point)) {
            openMedia(index);
        }
    });
    auto *scroll = grid->verticalScrollBar();
    connect(scroll, &QScrollBar::valueChanged, this, [this] {
        updateHover();
        loadNearEnd();
    });
    connect(scroll, &QScrollBar::rangeChanged, this, [this] { loadNearEnd(); });

    connect(&apiClient, &ApiClient::mediaAssetsChanged, this, [this] {
        resetMedia();
        refreshCounts();
    });
    connect(&apiClient, &ApiClient::systemTagTypesChanged, this, &GalleryView::refreshFavoriteAvailability);
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this](const int id, const int entityTypeId) {
        if (entityTypeId == mediaAssetEntityTypeId) {
            refreshAssetFavorite(id);
        }
    });
    if (navigation) {
        refreshAlbums();
    }
    refreshFavoriteAvailability();
    resetMedia();
}

void GalleryView::renderNavigation() {
    std::vector<SidebarNavigation::Entry> entries;
    const auto addFilter = [this, &entries](const MediaAssetFilter filter, const QString &label,
                                           const Icons::Resource &icon) {
        entries.push_back({filterEntryId(filter), label, Icons::get(icon),
                           sidebarCounts ? std::optional(sidebarCounts->filters.value(filter)) : std::nullopt});
    };
    addFilter(MediaAssetFilter::All, "Alle Medien", Icons::Gallery);
    addFilter(MediaAssetFilter::Artworks, "Kunstwerke", Icons::Images);
    addFilter(MediaAssetFilter::DanceVideos, "Tänze", Icons::Dance);
    addFilter(MediaAssetFilter::BodyProgress, "Körperentwicklung", Icons::Fitness);
    if (favoriteAvailable) addFilter(MediaAssetFilter::Favorites, "Favoriten", Icons::Favorite);
    addFilter(MediaAssetFilter::Unassigned, "Nicht zugeordnet", Icons::Octagon);

    for (const bool isSystem : {true, false}) {
        bool startsGroup = true;
        for (const auto &album : albums) {
            if (album.isSystem != isSystem) continue;
            entries.push_back({album.id, album.name, {},
                               sidebarCounts ? std::optional(sidebarCounts->albums.value(album.id)) : std::nullopt,
                               startsGroup});
            startsGroup = false;
        }
    }
    navigation->setEntries(entries);
}

void GalleryView::selectFilter(const MediaAssetFilter filter, const int albumId) {
    activeFilter = filter;
    activeAlbumId = albumId;
    if (navigation) {
        const QSignalBlocker blocker(navigation);
        navigation->selectEntry(albumId ? albumId : filterEntryId(filter));
    }
    setFilterPanelAvailable(filter == MediaAssetFilter::Artworks);
    if (filter == MediaAssetFilter::Artworks) loadArtworkArtists();
    resetMedia();
}

void GalleryView::refreshFavoriteAvailability() {
    const int revision = ++favoriteAvailabilityRevision;
    apiClient.getTagCatalog(*this, [this, revision](std::optional<TagCatalog> catalog) {
        if (revision != favoriteAvailabilityRevision || !catalog) {
            return;
        }
        const auto favorite = std::ranges::find(catalog->tags, QStringLiteral("favorite"), &TagListItem::systemKey);
        const bool available = favorite != catalog->tags.end()
            && std::ranges::contains(favorite->entityTypeIds, mediaAssetEntityTypeId);
        if (available == favoriteAvailable) {
            return;
        }
        favoriteAvailable = available;
        if (navigation) renderNavigation();
        emit favoriteAvailabilityChanged(available);
        if (!available && activeFilter == MediaAssetFilter::Favorites) {
            selectFilter(MediaAssetFilter::All);
        } else {
            resetMedia();
        }
        refreshCounts();
    });
}

void GalleryView::refreshAlbums(const bool showIcons) {
    const int revision = ++albumRevision;
    apiClient.getMediaAlbums(*this, [this, revision, showIcons](std::vector<MediaAlbum> result) {
        if (revision != albumRevision) return;
        albums = std::move(result);
        const auto fitness = std::ranges::find(albums, QStringLiteral("fitness_exercises"), &MediaAlbum::systemKey);
        fitnessAlbumId = fitness != albums.end() ? fitness->id : 0;
        renderNavigation();

        const auto icons = std::ranges::find(albums, QStringLiteral("icons"), &MediaAlbum::systemKey);
        if (showIcons && icons != albums.end()) {
            selectFilter(MediaAssetFilter::Icons, icons->id);
        } else if (activeAlbumId && !std::ranges::contains(albums, activeAlbumId, &MediaAlbum::id)) {
            selectFilter(MediaAssetFilter::All);
        }
    });
    refreshCounts();
}

void GalleryView::refreshCounts() {
    if (!navigation) return;
    const int revision = ++countRevision;
    apiClient.getMediaAssetCounts(*this, [this, revision](MediaAssetCounts counts) {
        if (revision != countRevision) return;
        sidebarCounts = std::move(counts);
        for (auto it = sidebarCounts->filters.cbegin(); it != sidebarCounts->filters.cend(); ++it) {
            navigation->setEntryCount(filterEntryId(it.key()), it.value());
        }
        for (const auto &album : albums) {
            navigation->setEntryCount(album.id, sidebarCounts->albums.value(album.id));
        }
    });
}

void GalleryView::refreshAssetFavorite(const int id) {
    refreshCounts();
    if (activeFilter == MediaAssetFilter::Favorites) {
        resetMedia();
        return;
    }
    if (std::ranges::find(assets, id, &MediaAsset::id) == assets.end()) {
        if (loading) resetMedia();
        return;
    }
    const int request = ++favoriteRequestRevision;
    favoriteRequests.insert(id, request);
    apiClient.getEntityTagOptions(id, *this, [this, id, request](std::optional<EntityTagOptions> options) {
        if (favoriteRequests.value(id) != request) return;
        favoriteRequests.remove(id);
        if (!options) return;
        const auto asset = std::ranges::find(assets, id, &MediaAsset::id);
        if (asset == assets.end()) return;
        const auto favorite = std::ranges::find(options->tags, QStringLiteral("favorite"), &TagListItem::systemKey);
        asset->favorite = favorite != options->tags.end() && std::ranges::contains(options->assignedTagIds, favorite->id);
        grid->viewport()->update();
    });
}

void GalleryView::resetMedia() {
    searchDelay->stop();
    ++mediaRevision;
    favoriteRequests.clear();
    loading = false;
    nextPage = 0;
    nextPageAt.clear();
    tiles->setHovered({});
    grid->clear();
    assets.clear();
    setStatusText({});
    grid->hide();
    notice->setText("Medien werden geladen …");
    notice->show();
    loadPage();
}

void GalleryView::loadPage() {
    if (loading || searchDelay->isActive()) return;
    loading = true;
    const int revision = mediaRevision;
    const QString title = searchText().trimmed();
    apiClient.getMediaAssets(activeFilter, activeAlbumId, nextPage, *this,
        [this, revision, searching = !title.isEmpty()](std::optional<MediaAssetPage> page) {
            if (revision != mediaRevision) return;
            if (!page) {
                if (assets.empty()) notice->setText("Die Galerie konnte nicht geladen werden.");
                loading = false;
                return;
            }
            nextPage = page->next;
            nextPageAt = activeFilter == MediaAssetFilter::BodyProgress && nextPage
                ? page->assets.back().progressAt : QString();
            for (auto &asset : page->assets) {
                auto *row = new QListWidgetItem(asset.displayName());
                row->setToolTip(asset.displayName());
                assets.push_back(std::move(asset));
                grid->addItem(row);
            }
            grid->setVisibleCardCount(grid->count());
            setStatusCount(grid->count(), "Medium geladen", "Medien geladen");
            loading = false;
            if (assets.empty()) {
                notice->setText(searching ? "Keine Treffer" : activeFilter == MediaAssetFilter::Artworks
                    ? "Keine Kunstwerke gefunden" : "Keine Medien vorhanden");
            } else {
                notice->hide();
                grid->show();
                QTimer::singleShot(0, this, &GalleryView::loadNearEnd);
            }
        }, title, artworkArtist->currentData().toInt(), nextPageAt);
}

void GalleryView::loadNearEnd() {
    const auto *scroll = grid->verticalScrollBar();
    if (nextPage && grid->isVisible() && scroll->maximum() - scroll->value() <= grid->gridSize().height() * 2) {
        loadPage();
    }
}

void GalleryView::updateHover() {
    const QPoint point = grid->viewport()->mapFromGlobal(QCursor::pos());
    const QModelIndex index = grid->viewport()->rect().contains(point) ? grid->indexAt(point) : QModelIndex{};
    const QRect thumbnail = thumbnailBounds(grid->visualRect(index));
    const bool overThumbnail = index.isValid() && activeFilter != MediaAssetFilter::Icons && thumbnail.contains(point);
    tiles->setHovered(overThumbnail && !assets[index.row()].isVideo() ? index : QModelIndex{});
    const bool opensMedia = overThumbnail && openArea(thumbnail, assets[index.row()].isVideo()).contains(point);
    const bool opensSource = !sourceAt(index, point).isEmpty();
    grid->viewport()->setCursor(opensMedia || opensSource ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

QUrl GalleryView::sourceAt(const QModelIndex &index, const QPoint &point) const {
    if (!index.isValid()) return {};
    const auto &asset = assets[index.row()];
    const QRect title = titleBounds(footerBounds(grid->visualRect(index)), asset.favorite);
    return title.contains(point) ? webSource(asset.sourceUrl) : QUrl{};
}

bool GalleryView::eventFilter(QObject *watched, QEvent *event) {
    if (watched == grid->viewport()) {
        switch (event->type()) {
            case QEvent::Resize:
                QTimer::singleShot(0, this, &GalleryView::loadNearEnd);
                break;
            case QEvent::MouseMove:
                updateHover();
                break;
            case QEvent::Leave:
                tiles->setHovered({});
                grid->viewport()->unsetCursor();
                break;
            default: break;
        }
    } else if (watched == grid && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            openMedia(grid->currentIndex());
            return true;
        }
    }
    return ViewTemplate::eventFilter(watched, event);
}

QPixmap GalleryView::thumbnail(const MediaAsset &asset) {
    if (activeFilter == MediaAssetFilter::Icons) return asset.icon;
    const int id = asset.id;
    if (const auto *preview = thumbnails.object(id)) return *preview;
    if (thumbnailRequests.size() >= maxThumbnailRequests || thumbnailRequests.contains(id)) return {};
    thumbnailRequests.insert(id);
    apiClient.getMediaThumbnail(id, *this, [this, id, revision = mediaRevision](const QPixmap &preview) {
        thumbnailRequests.remove(id);
        if (revision == mediaRevision) thumbnails.insert(id, new QPixmap(preview));
        grid->viewport()->update();
    });
    return {};
}

void GalleryView::importIcon() {
    importAsset(true);
}

void GalleryView::importMedia() {
    if (activeFilter == MediaAssetFilter::BodyProgress) {
        if (importingBodyProgress) return;
        const QString file = showMediaFileDialog(this, "Bild oder Video auswählen", MediaFileType::ImageOrVideo);
        if (file.isEmpty()) return;
        importingBodyProgress = true;
        setCursor(Qt::BusyCursor);
        if (bodyProgressImport) {
            bodyProgressImport->setEnabled(false);
            bodyProgressImport->setText("Medium wird importiert …");
        }
        apiClient.importMediaAsset(file, {.bodyProgress = true}, *this, [this](const bool saved) {
            importingBodyProgress = false;
            unsetCursor();
            if (bodyProgressImport) {
                bodyProgressImport->setEnabled(true);
                bodyProgressImport->setText("Bild oder Video hinzufügen");
            }
            if (!saved) QMessageBox::warning(this, "Medium importieren", "Das Medium konnte nicht importiert werden.");
        });
        return;
    }
    importAsset(false);
}

void GalleryView::importAsset(const bool icon) {
    AssetImportDialog dialog(window());
    dialog.setWindowTitle(icon ? "Icon importieren" : "Medium importieren");
    auto *form = new QFormLayout(&dialog);
    auto *fileRow = new QHBoxLayout;
    auto *filename = new QLineEdit(&dialog);
    filename->setReadOnly(true);
    filename->setPlaceholderText("Keine Datei ausgewählt");
    auto *chooseFile = new QPushButton("Datei auswählen …", &dialog);
    fileRow->addWidget(filename, 1);
    fileRow->addWidget(chooseFile);
    form->addRow(icon ? "Bild" : "Bild oder Video", fileRow);

    auto *title = new QLineEdit(&dialog);
    form->addRow("Titel (optional)", title);
    auto *source = new QLineEdit(&dialog);
    source->setPlaceholderText("https://");
    form->addRow("Quellen-URL (optional)", source);
    QComboBox *album = nullptr;
    if (!icon) {
        album = new QComboBox(&dialog);
        album->setMinimumHeight(Theme::metric("formFieldHeight"));
        album->addItem("Kein Album", 0);
        form->addRow("Album", album);
        const auto addAlbums = [album](const std::vector<MediaAlbum> &choices) {
            for (const auto &choice : choices) {
                if (!choice.isSystem) album->addItem(choice.name, choice.id);
            }
        };
        if (albums.empty()) apiClient.getMediaAlbums(dialog, addAlbums);
        else addAlbums(albums);
    }

    auto *favorite = new QCheckBox("Favorit", &dialog);
    form->addRow(favorite);
    form->setRowVisible(favorite, favoriteAvailable);
    connect(this, &GalleryView::favoriteAvailabilityChanged, &dialog, [form, favorite](const bool available) {
        form->setRowVisible(favorite, available);
    });
    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    form->addRow(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *submit = buttons->button(QDialogButtonBox::Save);
    submit->setText("Importieren");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");

    QString file;
    const auto refreshSubmit = [&] {
        submit->setEnabled(!file.isEmpty()
            && (source->text().trimmed().isEmpty() || !webSource(source->text()).isEmpty()));
    };
    connect(chooseFile, &QPushButton::clicked, &dialog, [&] {
        const QString selected = showMediaFileDialog(&dialog, icon ? "Icon auswählen" : "Medium auswählen",
            icon ? MediaFileType::Image : MediaFileType::ImageOrVideo);
        if (selected.isEmpty()) return;
        file = selected;
        filename->setText(QFileInfo(file).fileName());
        refreshSubmit();
    });
    connect(source, &QLineEdit::textChanged, &dialog, [&] {
        const bool invalid = !source->text().trimmed().isEmpty() && webSource(source->text()).isEmpty();
        status->setText("Gib eine vollständige Web-URL mit http:// oder https:// ein.");
        status->setVisible(invalid);
        refreshSubmit();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        dialog.importing = true;
        form->parentWidget()->setEnabled(false);
        buttons->setEnabled(false);
        status->setText(icon ? "Icon wird importiert …" : "Medium wird importiert …");
        status->show();
        apiClient.importMediaAsset(file, {
            .title = title->text().trimmed(),
            .sourceUrl = source->text().trimmed(),
            .albumId = album ? album->currentData().toInt() : 0,
            .favorite = favoriteAvailable && favorite->isChecked(),
            .icon = icon,
        }, dialog, [&](const bool saved) {
            dialog.importing = false;
            if (saved) {
                dialog.accept();
                return;
            }
            form->parentWidget()->setEnabled(true);
            buttons->setEnabled(true);
            status->setText(icon ? "Das Icon konnte nicht importiert werden." : "Das Medium konnte nicht importiert werden.");
            refreshSubmit();
        });
    });

    prepareFormDialog(dialog, *buttons);
    refreshSubmit();
    if (execDialog(dialog) != QDialog::Accepted) return;
    if (icon) refreshAlbums(true);
    else selectFilter(MediaAssetFilter::All);
}

void GalleryView::addArtwork() {
    if (!showArtworkDialog(this, apiClient)) return;
    {
        const QSignalBlocker blocker(artworkArtist);
        artworkArtist->setCurrentIndex(0);
    }
    selectFilter(MediaAssetFilter::Artworks);
    refreshCounts();
}

void GalleryView::editArtwork(const MediaAsset &asset) {
    apiClient.getArtwork(asset.id, *this, [this, asset](const auto &artwork) {
        if (artwork && showArtworkDialog(this, apiClient, asset.id, *artwork, asset.filename)) {
            thumbnails.remove(asset.id);
            resetMedia();
        }
    });
}

void GalleryView::loadArtworkArtists() {
    apiClient.getPersons(*this, [this](const auto &persons) {
        if (!persons) return;
        const int selected = artworkArtist->currentData().toInt();
        {
            const QSignalBlocker blocker(artworkArtist);
            artworkArtist->clear();
            artworkArtist->addItem("Alle Künstler", 0);
            addPersonChoices(*artworkArtist, *persons);
            artworkArtist->setCurrentIndex(qMax(0, artworkArtist->findData(selected)));
        }
        if (activeFilter == MediaAssetFilter::Artworks && artworkArtist->currentData().toInt() != selected) {
            resetMedia();
        }
    });
}

void GalleryView::createAlbum() {
    editAlbum(0, {});
}

void GalleryView::editAlbum(const int id, const QString &name) {
    const auto entered = showTextInputDialog(this, id ? "Album umbenennen" : "Album erstellen",
        "Name", id ? "Speichern" : "Erstellen", name);
    if (!entered || entered->trimmed().isEmpty()) return;
    apiClient.saveMediaAlbum(id, entered->trimmed(), *this, [this](const bool success) {
        if (success) refreshAlbums();
    });
}

void GalleryView::showAlbumMenu(const int id, const QString &name, const QPoint &position) {
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Edit), "Album umbenennen", this, [this, id, name] { editAlbum(id, name); });
    menu.addAction(Icons::get(Icons::Delete), "Album löschen", this, [this, id, name] {
        if (QMessageBox::question(this, "Album löschen",
                QString("„%1“ löschen? Die Medien bleiben erhalten.").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        apiClient.deleteMediaAlbum(id, *this, [this, id](const bool success) {
            if (!success) return;
            if (activeAlbumId == id) {
                selectFilter(MediaAssetFilter::All);
            } else {
                resetMedia();
            }
            refreshAlbums();
        });
    });
    menu.exec(position);
}

void GalleryView::showMediaMenu(const QPoint &position) {
    const QModelIndex index = grid->indexAt(position);
    if (!index.isValid()) return;
    grid->setCurrentRow(index.row());
    const MediaAsset asset = assets[index.row()];

    const bool icons = activeFilter == MediaAssetFilter::Icons;
    const bool fitness = isFitnessAlbum();
    EntityContextMenu::Actions actions{
        .extra = {{Icons::get(Icons::Download), "Herunterladen", [this, asset] {
            const QString path = showSaveFileDialog(this, "Datei herunterladen", asset.filename);
            if (!path.isEmpty()) apiClient.downloadMediaAsset(asset.id, path);
        }}},
        .showFavorite = !icons && !fitness
    };
    if (!fitness) {
        if (activeFilter != MediaAssetFilter::BodyProgress) {
            if (icons) {
                actions.extra.push_back({Icons::get(Icons::Edit), "Umbenennen", [this, asset] { renameIcon(asset); }});
            } else {
                actions.edit = [this, asset] { editMedia(asset); };
            }
            actions.extra.push_back({
                Icons::get(Icons::Edit), "Medientitel bearbeiten", [this, asset] { editMediaTitle(asset); }
            });
            if (asset.isArtwork()) {
                actions.extra.push_back({
                    Icons::get(Icons::Edit), "Kunstwerk bearbeiten", [this, asset] { editArtwork(asset); }
                });
            }
        }
        actions.remove = [this, asset] {
            const QString question = (asset.isArtwork() ? QString("„%1“ samt Bild löschen?")
                                                         : QString("„%1“ löschen?")).arg(asset.displayName());
            if (QMessageBox::question(this, asset.isArtwork() ? "Kunstwerk löschen" : "Medium löschen", question,
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteMediaAssets({asset.id}, *this, [](bool) {});
            }
        };
    }
    EntityContextMenu::popup(*this, apiClient, mediaAssetEntityTypeId, asset.id,
                             grid->viewport()->mapToGlobal(position), std::move(actions));
}

void GalleryView::renameIcon(const MediaAsset &asset) {
    const auto result = showTextInputDialog(this, "Icon umbenennen", "Dateiname", "Speichern", asset.filename);
    if (!result) return;
    QString filename = result->trimmed();
    if (filename.isEmpty()) return;
    if (!filename.endsWith(".webp", Qt::CaseInsensitive)) filename.append(".webp");
    if (filename == asset.filename) return;
    apiClient.renameMediaIcon(asset.id, filename, *this, [this](const bool success) {
        if (success) resetMedia();
    });
}

void GalleryView::editMediaTitle(const MediaAsset &asset) {
    const auto result = showTextInputDialog(this, "Medientitel bearbeiten", "Titel (optional)", "Speichern", asset.title);
    if (!result) return;
    const QString title = result->trimmed();
    if (title == asset.title) return;
    apiClient.setMediaAssetTitle(asset.id, title, *this, [this](const bool success) {
        if (success) resetMedia();
    });
}

void GalleryView::editMedia(const MediaAsset &asset) {
    QDialog dialog(window());
    dialog.setWindowTitle("Medium bearbeiten");
    auto *layout = new QFormLayout(&dialog);
    auto *albumField = new QComboBox(&dialog);
    albumField->setMinimumHeight(Theme::metric("formFieldHeight"));
    albumField->setPlaceholderText("Album auswählen");
    albumField->addItem("Kein Album", 0);
    for (const MediaAlbum &album : albums) {
        if (!album.isSystem || album.id == asset.albumId) {
            albumField->addItem(album.name, album.id);
        }
        if (album.isSystem && album.id == asset.albumId) albumField->setEnabled(false);
    }
    albumField->setCurrentIndex(albumField->findData(asset.albumId));
    layout->addRow("&Album", albumField);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted) return;

    const int albumId = albumField->currentData().toInt();
    const bool albumChanged = albumField->currentIndex() >= 0 && albumId != asset.albumId;
    if (albumChanged) {
        apiClient.assignMediaAssets({asset.id}, albumId, *this, [this](const bool saved) {
            if (saved) {
                resetMedia();
                refreshCounts();
            }
        });
    }
}

void GalleryView::openMedia(const QModelIndex &index) {
    if (!index.isValid()) return;
    const MediaAsset asset = assets[index.row()];
    if (activeFilter == MediaAssetFilter::Icons) return;
    if (asset.isVideo()) emit videoRequested(asset.id, asset.displayName());
    else openImage(asset);
}

void GalleryView::openImage(const MediaAsset &asset) {
    showMediaAssetImage(this, apiClient, asset.id, asset.isGif(),
                        isFitnessAlbum() ? asset.displayName() : QString());
}
