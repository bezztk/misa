#pragma once

#include "../models/MediaAsset.h"

#include <QCache>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class GalleryTileDelegate;
class QButtonGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QModelIndex;
class QPushButton;
class QScrollArea;
class QTimer;
class QUrl;

class GalleryView final : public QWidget {
    Q_OBJECT

public:
    explicit GalleryView(ApiClient &apiClient, QWidget *parent = nullptr, bool bodyProgressOnly = false);
    void importMedia();
    void addArtwork();
    void importIcon();
    void createAlbum();

signals:
    void videoRequested(int assetId, const QString &title);
    void favoriteAvailabilityChanged(bool available);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class GalleryTileDelegate;

    QPushButton *addFilterButton(QHBoxLayout &layout, const QString &name, MediaAssetFilter filter,
                                 int albumId = 0, bool editableAlbum = false);
    void selectFilter(QPushButton &button, MediaAssetFilter filter, int albumId = 0);
    void refreshAlbums(bool showIcons = false);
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
    QScrollArea *navigation;
    QButtonGroup *filterButtons;
    QPushButton *allMedia;
    QPushButton *artworks;
    QPushButton *favoritesFilter;
    QPushButton *bodyProgressImport = nullptr;
    QLineEdit *search;
    QComboBox *artworkArtist;
    QTimer *searchDelay;
    QHBoxLayout *systemAlbums;
    QHBoxLayout *userAlbums;
    QListWidget *grid;
    QLabel *notice;
    GalleryTileDelegate *tiles;
    std::vector<MediaAlbum> albums;
    std::vector<MediaAsset> assets;
    QCache<int, QPixmap> thumbnails{384};
    QSet<int> thumbnailRequests;
    MediaAssetFilter activeFilter = MediaAssetFilter::All;
    int activeAlbumId = 0;
    int fitnessAlbumId = 0;
    int mediaRevision = 0;
    int albumRevision = 0;
    int favoriteAvailabilityRevision = 0;
    int nextPage = 0;
    QString nextPageAt;
    bool loading = false;
    bool importingBodyProgress = false;
    bool favoriteAvailable = false;
};
