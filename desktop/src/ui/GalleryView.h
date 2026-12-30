#pragma once

#include "ViewTemplate.h"
#include "../models/MediaAsset.h"

#include <QCache>
#include <QHash>
#include <QPixmap>
#include <QSet>

#include <optional>
#include <vector>

class ApiClient;
class CenteredCardGrid;
class GalleryTileDelegate;
class QComboBox;
class QLabel;
class QModelIndex;
class QPushButton;
class QTimer;
class QUrl;
class SidebarNavigation;

class GalleryView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit GalleryView(ApiClient &apiClient, QWidget *parent = nullptr, bool bodyProgressOnly = false);

signals:
    void videoRequested(int assetId, const QString &title);
    void favoriteAvailabilityChanged(bool available);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class GalleryTileDelegate;

    void importMedia();
    void addArtwork();
    void importIcon();
    void createAlbum();
    void renderNavigation();
    void selectFilter(MediaAssetFilter filter, int albumId = 0);
    void refreshAlbums(bool showIcons = false);
    void refreshCounts();
    void refreshAssetFavorite(int id);
    void refreshFavoriteAvailability();
    void editAlbum(int id, const QString &name);
    void showAlbumMenu(int id, const QString &name, const QPoint &position);
    void resetMedia();
    void importAsset(bool icon);
    void loadPage();
    void loadNearEnd();
    void updateHover();
    void showMediaMenu(const QPoint &position);
    void editMedia(const MediaAsset &asset);
    void editMediaTitle(const MediaAsset &asset);
    void editArtwork(const MediaAsset &asset);
    void loadArtworkArtists();
    void renameIcon(const MediaAsset &asset);
    void openMedia(const QModelIndex &index);
    void openImage(const MediaAsset &asset);
    bool isFitnessAlbum() const { return fitnessAlbumId != 0 && activeAlbumId == fitnessAlbumId; }
    QUrl sourceAt(const QModelIndex &index, const QPoint &point) const;
    QPixmap thumbnail(const MediaAsset &asset);

    ApiClient &apiClient;
    SidebarNavigation *navigation = nullptr;
    QPushButton *bodyProgressImport = nullptr;
    QComboBox *artworkArtist;
    QTimer *searchDelay;
    CenteredCardGrid *grid;
    QLabel *notice;
    GalleryTileDelegate *tiles;
    std::vector<MediaAlbum> albums;
    std::optional<MediaAssetCounts> sidebarCounts;
    std::vector<MediaAsset> assets;
    QCache<int, QPixmap> thumbnails{384};
    QSet<int> thumbnailRequests;
    QHash<int, int> favoriteRequests;
    MediaAssetFilter activeFilter = MediaAssetFilter::All;
    int activeAlbumId = 0;
    int fitnessAlbumId = 0;
    int mediaRevision = 0;
    int albumRevision = 0;
    int countRevision = 0;
    int favoriteAvailabilityRevision = 0;
    int favoriteRequestRevision = 0;
    int nextPage = 0;
    QString nextPageAt;
    bool loading = false;
    bool importingBodyProgress = false;
    bool favoriteAvailable = false;
};
