#include "GalleryView.h"

#include "../api/ApiClient.h"
#include "ArtworkDialog.h"
#include "CoverCard.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "Theme.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QAudioOutput>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoWidget>

#include <optional>

namespace {
constexpr int navigationTabHeight = 44;
constexpr int mediaPreviewSize = 240;
constexpr QSize galleryIconPreview{128, 128};
constexpr int maxThumbnailRequests = 8;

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
    return slot.adjusted(0, 0, -gap, -gap);
}

QRect thumbnailBounds(const QRect &slot) {
    const QRect card = cardBounds(slot);
    return QRect(card.topLeft(), QSize(card.width(), card.width()));
}

QRect openArea(const QRect &thumbnail, const bool video) {
    if (!video) return thumbnail;
    QRect area(QPoint(), QSize(96, 62));
    area.moveCenter(thumbnail.center());
    return area.intersected(thumbnail);
}

QWidget *navigationDivider(QWidget *parent, const Qt::Orientation orientation) {
    auto *divider = new QWidget(parent);
    divider->setObjectName("galleryNavigationDivider");
    divider->setAttribute(Qt::WA_StyledBackground);
    if (orientation == Qt::Vertical) {
        divider->setFixedSize(Theme::metric("borderWidth"), Theme::metric("iconAction"));
    } else {
        divider->setFixedHeight(Theme::metric("borderWidth"));
    }
    return divider;
}

void paintBadge(QPainter &painter, const QRect &bounds, const QIcon &icon, const int inset) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::color("mediaScrim"));
    painter.drawRoundedRect(bounds, 4, 4);
    icon.paint(&painter, bounds.adjusted(inset, inset, -inset, -inset));
}

class GalleryMediaGrid final : public QListWidget {
public:
    explicit GalleryMediaGrid(QWidget *parent) : QListWidget(parent) {
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        // Qt wraps on the full cell and compares against the inclusive right edge.
        // Let only the trailing gap extend into the reserved scrollbar gutter.
        setViewportMargins(0, 0, -Theme::metric("spaceSm") - 1, 0);
    }
};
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
        paintDetails(*painter, option.font, asset, QRect(card.left(), thumbnail.bottom() + 1,
                                                        card.width(), cardInfoHeight()));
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
    static void paintDetails(QPainter &painter, QFont font, const MediaAsset &asset, const QRect &footer) {
        const int inset = Theme::metric("spaceMd");
        const int lineHeight = Theme::metric("fontBody") + Theme::metric("spaceXs");
        constexpr int favoriteSize = 20;
        QRect title(footer.left() + inset, footer.top() + (footer.height() - 2 * lineHeight) / 2,
                    footer.width() - 2 * inset, lineHeight);
        if (asset.favorite) {
            static const QIcon favorite = Icons::get(Icons::Like);
            const QRect icon(footer.right() + 1 - inset - favoriteSize, footer.center().y() - favoriteSize / 2,
                             favoriteSize, favoriteSize);
            favorite.paint(&painter, icon);
            title.setRight(icon.left() - inset);
        }

        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter.setFont(font);
        painter.setPen(Theme::color("textPrimary"));
        painter.drawText(title, coverCardTextFlags,
                         QFontMetrics(font).elidedText(asset.displayName(), Qt::ElideRight, title.width()));

        font.setPixelSize(Theme::metric("fontCaption"));
        font.setWeight(QFont::Normal);
        painter.setFont(font);
        painter.setPen(Theme::color("textSecondary"));
        painter.drawText(title.translated(0, lineHeight), coverCardTextFlags,
                         germanUiLocale().toString(asset.addedDate, "dd.MM.yyyy"));
    }

    GalleryView &view;
    mutable ImageExpandHover hover;
    QPersistentModelIndex hovered;
    bool active = false;
};

GalleryView::GalleryView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    const int gap = Theme::metric("spaceSm");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *navigationBar = new QWidget(this);
    navigationBar->setStyleSheet(Theme::style(Theme::galleryNavigation));
    auto *navigationBarLayout = new QVBoxLayout(navigationBar);
    navigationBarLayout->setContentsMargins(0, 0, 0, 0);
    navigationBarLayout->setSpacing(0);

    navigation = new QScrollArea(navigationBar);
    navigation->setObjectName("galleryNavigation");
    navigation->setAccessibleName("Galerie-Navigation");
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->setWidgetResizable(true);
    navigation->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    navigation->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    navigation->setFixedHeight(navigationTabHeight);
    auto *scrollBar = navigation->horizontalScrollBar();
    connect(scrollBar, &QScrollBar::rangeChanged, navigation,
            [area = navigation, scrollBar](const int min, const int max) {
        area->setFixedHeight(navigationTabHeight + (min < max ? scrollBar->sizeHint().height() : 0));
    });
    filterButtons = new QButtonGroup(navigation);

    auto *navigationContent = new QWidget;
    auto *navigationLayout = new QHBoxLayout(navigationContent);
    navigationLayout->setContentsMargins(gap, 0, gap, 0);
    navigationLayout->setSpacing(0);
    navigationLayout->setSizeConstraint(QLayout::SetMinimumSize);
    allMedia = addFilterButton(*navigationLayout, "Alle Medien", MediaAssetFilter::All);
    artworks = addFilterButton(*navigationLayout, "Kunstwerke", MediaAssetFilter::Artworks);
    addFilterButton(*navigationLayout, "Favoriten", MediaAssetFilter::Favorites);
    addFilterButton(*navigationLayout, "Nicht zugeordnet", MediaAssetFilter::Unassigned);

    const auto addAlbumGroup = [navigationContent, navigationLayout, gap] {
        auto *group = new QWidget(navigationContent);
        auto *groupLayout = new QHBoxLayout(group);
        groupLayout->setContentsMargins(gap, 0, 0, 0);
        groupLayout->setSpacing(gap);
        groupLayout->addWidget(navigationDivider(group, Qt::Vertical), 0, Qt::AlignVCenter);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(0);
        groupLayout->addLayout(buttons);
        navigationLayout->addWidget(group);
        group->hide();
        return buttons;
    };
    systemAlbums = addAlbumGroup();
    userAlbums = addAlbumGroup();
    navigationLayout->addStretch();
    allMedia->setChecked(true);
    navigation->setWidget(navigationContent);
    navigationBarLayout->addWidget(navigation);
    navigationBarLayout->addWidget(navigationDivider(navigationBar, Qt::Horizontal));
    layout->addWidget(navigationBar);

    auto *filters = new QWidget(this);
    auto *filterLayout = new QHBoxLayout(filters);
    filterLayout->setContentsMargins(gap, gap, gap, 0);
    search = addSearchField(*filterLayout, "Medien nach Namen suchen");
    artworkArtist = addFilterComboBox(*filterLayout, "Kunstwerke nach Künstler filtern");
    artworkArtist->addItem("Alle Künstler", 0);
    artworkArtist->hide();
    layout->addWidget(filters);
    searchDelay = new QTimer(this);
    searchDelay->setSingleShot(true);
    searchDelay->setInterval(250);
    connect(search, &QLineEdit::textChanged, searchDelay, qOverload<>(&QTimer::start));
    connect(searchDelay, &QTimer::timeout, this, &GalleryView::resetMedia);
    connect(artworkArtist, &QComboBox::currentIndexChanged, this, &GalleryView::resetMedia);
    connect(&apiClient, &ApiClient::personsChanged, this, [this] {
        if (activeFilter == MediaAssetFilter::Artworks) loadArtworkArtists();
    });

    auto *content = new QWidget(this);
    auto *mediaLayout = new QVBoxLayout(content);
    mediaLayout->setContentsMargins(gap, gap, 0, 0);
    notice = new QLabel(content);
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    mediaLayout->addWidget(notice, 1);

    grid = new GalleryMediaGrid(content);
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
    grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setFrameShape(QFrame::NoFrame);
    setMinimumWidth(mediaPreviewSize + 2 * gap + grid->verticalScrollBar()->sizeHint().width());
    grid->viewport()->setMouseTracking(true);
    grid->viewport()->installEventFilter(this);
    grid->installEventFilter(this);
    tiles = new GalleryTileDelegate(*this, *grid);
    grid->setItemDelegate(tiles);
    mediaLayout->addWidget(grid, 1);
    layout->addWidget(content, 1);

    connect(grid, &QListWidget::customContextMenuRequested, this, &GalleryView::showMediaMenu);
    connect(grid, &QListWidget::doubleClicked, this, &GalleryView::openMedia);
    connect(grid, &QListWidget::clicked, this, [this](const QModelIndex &index) {
        if (!index.isValid() || activeFilter == MediaAssetFilter::Icons) return;
        const QPoint point = grid->viewport()->mapFromGlobal(QCursor::pos());
        if (QApplication::keyboardModifiers() == Qt::NoModifier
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

    refreshAlbums();
    resetMedia();
}

QPushButton *GalleryView::addFilterButton(QHBoxLayout &layout, const QString &name,
        const MediaAssetFilter filter, const int albumId, const bool editableAlbum) {
    auto *button = new QPushButton(QString(name).replace("&", "&&"), layout.parentWidget());
    button->setAccessibleName(name);
    button->setCheckable(true);
    button->setFixedHeight(navigationTabHeight);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    filterButtons->addButton(button);
    layout.addWidget(button, 0, Qt::AlignVCenter);
    connect(button, &QPushButton::clicked, this, [this, button, filter, albumId] {
        if (activeFilter != filter || activeAlbumId != albumId) selectFilter(*button, filter, albumId);
    });
    if (editableAlbum) {
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QPushButton::customContextMenuRequested, this, [this, button, albumId, name](const QPoint &point) {
            showAlbumMenu(albumId, name, button->mapToGlobal(point));
        });
    }
    return button;
}

void GalleryView::selectFilter(QPushButton &button, const MediaAssetFilter filter, const int albumId) {
    activeFilter = filter;
    activeAlbumId = albumId;
    button.setChecked(true);
    navigation->ensureWidgetVisible(&button, 0, 0);
    artworkArtist->setVisible(filter == MediaAssetFilter::Artworks);
    if (filter == MediaAssetFilter::Artworks) loadArtworkArtists();
    resetMedia();
}

void GalleryView::refreshAlbums(const bool showIcons) {
    const int revision = ++albumRevision;
    apiClient.getMediaAlbums(*this, [this, revision, showIcons](std::vector<MediaAlbum> result) {
        if (revision != albumRevision) return;
        for (auto *group : {systemAlbums, userAlbums}) {
            while (auto *item = group->takeAt(0)) {
                delete item->widget();
                delete item;
            }
        }
        albums = std::move(result);
        QPushButton *currentAlbum = nullptr;
        QPushButton *iconsButton = nullptr;
        int iconsAlbumId = 0;
        for (const MediaAlbum &album : albums) {
            const bool icons = album.systemKey == "icons";
            const auto filter = icons ? MediaAssetFilter::Icons : MediaAssetFilter::Album;
            auto *group = album.isSystem ? systemAlbums : userAlbums;
            auto *button = addFilterButton(*group, album.name, filter, album.id, !album.isSystem);
            if (album.id == activeAlbumId) currentAlbum = button;
            if (icons) {
                iconsButton = button;
                iconsAlbumId = album.id;
            }
        }
        for (auto *group : {systemAlbums, userAlbums}) {
            group->parentWidget()->setVisible(group->count() > 0);
        }
        if (showIcons && iconsButton) {
            selectFilter(*iconsButton, MediaAssetFilter::Icons, iconsAlbumId);
        } else if (currentAlbum) {
            currentAlbum->setChecked(true);
        } else if (activeAlbumId) {
            selectFilter(*allMedia, MediaAssetFilter::All);
        }
        if (auto *tab = filterButtons->checkedButton()) {
            QTimer::singleShot(0, tab, [this, tab] {
                if (tab->isChecked()) navigation->ensureWidgetVisible(tab, 0, 0);
            });
        }
    });
}

void GalleryView::resetMedia() {
    searchDelay->stop();
    ++mediaRevision;
    loading = false;
    nextPage = 0;
    tiles->setHovered({});
    grid->clear();
    assets.clear();
    grid->hide();
    notice->setText("Medien werden geladen …");
    notice->show();
    loadPage();
}

void GalleryView::loadPage() {
    if (loading || searchDelay->isActive()) return;
    loading = true;
    const int revision = mediaRevision;
    const QString title = search->text().trimmed();
    apiClient.getMediaAssets(activeFilter, activeAlbumId, nextPage, *this,
        [this, revision, searching = !title.isEmpty()](std::optional<MediaAssetPage> page) {
            if (revision != mediaRevision) return;
            if (!page) {
                if (assets.empty()) notice->setText("Die Galerie konnte nicht geladen werden.");
                loading = false;
                return;
            }
            nextPage = page->next;
            for (auto &asset : page->assets) {
                auto *row = new QListWidgetItem(asset.displayName());
                row->setToolTip(asset.displayName());
                assets.push_back(std::move(asset));
                grid->addItem(row);
            }
            loading = false;
            if (assets.empty()) {
                notice->setText(searching ? "Keine Treffer" : activeFilter == MediaAssetFilter::Artworks
                    ? "Keine Kunstwerke gefunden" : "Keine Medien vorhanden");
            } else {
                notice->hide();
                grid->show();
                QTimer::singleShot(0, this, &GalleryView::loadNearEnd);
            }
        }, title, artworkArtist->currentData().toInt());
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
    grid->viewport()->setCursor(overThumbnail && openArea(thumbnail, assets[index.row()].isVideo()).contains(point)
        ? Qt::PointingHandCursor : Qt::ArrowCursor);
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
    return QWidget::eventFilter(watched, event);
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
    const QString file = showMediaFileDialog(this, "Icon hinzufügen", MediaFileType::Image);
    if (file.isEmpty()) return;
    apiClient.importMediaAsset(file, *this, [this](const bool success) {
        if (success) refreshAlbums(true);
    }, true);
}

void GalleryView::importMedia() {
    const QString file = showMediaFileDialog(this, "Medium hinzufügen", MediaFileType::ImageOrVideo);
    if (file.isEmpty()) return;
    apiClient.importMediaAsset(file, *this, [this](const bool success) {
        if (success) selectFilter(*allMedia, MediaAssetFilter::All);
    });
}

void GalleryView::addArtwork() {
    if (!showArtworkDialog(this, apiClient)) return;
    {
        const QSignalBlocker blocker(artworkArtist);
        artworkArtist->setCurrentIndex(0);
    }
    selectFilter(*artworks, MediaAssetFilter::Artworks);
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
            addPersonChoices(*artworkArtist, *persons, [selected](const Person &person) {
                return person.categoryId == artistCategoryId || person.id == selected;
            });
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
                selectFilter(*allMedia, MediaAssetFilter::All);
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

    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Download), "Herunterladen", this, [this, asset] {
        const QString path = showSaveFileDialog(this, "Datei herunterladen", asset.filename);
        if (!path.isEmpty()) apiClient.downloadMediaAsset(asset.id, path);
    });
    if (activeFilter == MediaAssetFilter::Icons) {
        menu.addAction(Icons::get(Icons::Edit), "Umbenennen", this, [this, asset] { renameIcon(asset); });
    } else {
        menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, asset] { editMedia(asset); });
    }
    menu.addAction(Icons::get(Icons::Edit), "Medientitel bearbeiten", this, [this, asset] { editMediaTitle(asset); });
    if (asset.isArtwork()) {
        menu.addAction(Icons::get(Icons::Edit), "Kunstwerk bearbeiten", this, [this, asset] { editArtwork(asset); });
    }
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, asset] {
        const QString question = (asset.isArtwork() ? QString("„%1“ samt Bild löschen?")
                                                     : QString("„%1“ löschen?")).arg(asset.displayName());
        if (QMessageBox::question(this, asset.isArtwork() ? "Kunstwerk löschen" : "Medium löschen", question,
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            apiClient.deleteMediaAssets({asset.id}, *this, [this](const bool success) {
                if (success) resetMedia();
            });
        }
    });
    menu.exec(grid->viewport()->mapToGlobal(position));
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

    auto *favoriteField = new QCheckBox("Favorit", &dialog);
    favoriteField->setChecked(asset.favorite);
    layout->addRow(favoriteField);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted) return;

    const int albumId = albumField->currentData().toInt();
    const bool albumChanged = albumField->currentIndex() >= 0 && albumId != asset.albumId;
    const bool favorite = favoriteField->isChecked();
    const bool favoriteChanged = asset.favorite != favorite;

    const auto saveFavorite = [this, id = asset.id, albumChanged, favoriteChanged, favorite](const bool assigned) {
        if (!assigned) return;
        if (!favoriteChanged) {
            if (albumChanged) resetMedia();
            return;
        }
        apiClient.setMediaAssetFavorite(id, favorite, *this, [this, id, favorite, albumChanged](const bool success) {
            if (albumChanged || (success && activeFilter == MediaAssetFilter::Favorites)) {
                resetMedia();
            } else if (success) {
                for (auto &item : assets) {
                    if (item.id == id) {
                        item.favorite = favorite;
                        grid->viewport()->update();
                        break;
                    }
                }
            }
        });
    };
    if (albumChanged) {
        apiClient.assignMediaAssets({asset.id}, albumId, *this, saveFavorite);
    } else {
        saveFavorite(true);
    }
}

void GalleryView::openMedia(const QModelIndex &index) {
    if (!index.isValid()) return;
    const MediaAsset asset = assets[index.row()];
    if (activeFilter == MediaAssetFilter::Icons) return;
    if (asset.isVideo()) playVideo(asset);
    else openImage(asset);
}

void GalleryView::openImage(const MediaAsset &asset) {
    showMediaAssetImage(this, apiClient, asset.id);
}

void GalleryView::playVideo(const MediaAsset &asset) {
    QDialog dialog(window());
    dialog.setWindowTitle(asset.displayName());
    auto *layout = new QVBoxLayout(&dialog);
    auto *video = new QVideoWidget(&dialog);
    video->setAspectRatioMode(Qt::KeepAspectRatio);
    layout->addWidget(video, 1);

    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);

    auto *controls = new QHBoxLayout;
    auto *play = new QPushButton(Icons::get(Icons::Play), "Wiedergabe", &dialog);
    auto *seek = new QSlider(Qt::Horizontal, &dialog);
    seek->setAccessibleName("Wiedergabeposition");
    seek->setRange(0, 1000);
    seek->setEnabled(false);
    auto *time = new QLabel("00:00 / " + durationText(asset.durationMs), &dialog);
    controls->addWidget(play);
    controls->addWidget(seek, 1);
    controls->addWidget(time);
    layout->addLayout(controls);

    QAudioOutput audio;
    QMediaPlayer player;
    player.setAudioOutput(&audio);
    player.setVideoOutput(video);
    connect(play, &QPushButton::clicked, &dialog, [&player] {
        if (player.isPlaying()) player.pause();
        else player.play();
    });
    connect(&player, &QMediaPlayer::playingChanged, &dialog, [play](const bool playing) {
        play->setText(playing ? "Pause" : "Wiedergabe");
        play->setIcon(Icons::get(playing ? Icons::Pause : Icons::Play));
    });
    const auto updateTime = [&player, time, seek, duration = asset.durationMs] {
        const qint64 total = player.duration() > 0 ? player.duration() : duration;
        time->setText(durationText(player.position()) + " / " + durationText(total));
        if (!seek->isSliderDown() && total > 0) seek->setValue(int(player.position() * 1000 / total));
    };
    connect(&player, &QMediaPlayer::positionChanged, &dialog, updateTime);
    connect(&player, &QMediaPlayer::durationChanged, &dialog, updateTime);
    connect(&player, &QMediaPlayer::seekableChanged, seek, &QSlider::setEnabled);
    connect(seek, &QSlider::actionTriggered, &dialog, [&player, seek] {
        player.setPosition(player.duration() * seek->sliderPosition() / 1000);
    });
    connect(&player, &QMediaPlayer::errorOccurred, &dialog, [status, play](QMediaPlayer::Error, const QString &error) {
        status->setText("Das Video konnte nicht wiedergegeben werden. " + error);
        status->show();
        play->setEnabled(false);
    });

    prepareDialog(dialog);
    dialog.resize((window()->size() * 0.8).boundedTo(QSize(1100, 780)));
    player.setSource(ApiClient::mediaAssetUrl(asset.id));
    player.play();
    execDialog(dialog);
}
