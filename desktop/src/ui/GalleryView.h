#pragma once

#include "../models/MediaAsset.h"

#include <QCache>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class GalleryTileDelegate;
class QLabel;
class QListWidget;
class QModelIndex;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class GalleryView final : public QWidget {
public:
    explicit GalleryView(ApiClient &apiClient, QWidget *parent = nullptr);
    void importMedia();
    void importIcon();
    void createAlbum();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class GalleryTileDelegate;

    void refreshAlbums();
    void editAlbum(int id, const QString &name);
    void showAlbumMenu(const QPoint &position);
    void resetMedia();
    void loadPage();
    void loadNearEnd();
    void updateGridSize();
    void updateHover();
    void showMediaMenu(const QPoint &position);
    void editMedia(const MediaAsset &asset);
    void renameIcon(const MediaAsset &asset);
    void openMedia(const QModelIndex &index);
    void openImage(const MediaAsset &asset);
    void playVideo(const MediaAsset &asset);
    QPixmap thumbnail(const MediaAsset &asset);

    ApiClient &apiClient;
    QTreeWidget *sidebar;
    QToolButton *sidebarToggle;
    QTreeWidgetItem *allMedia;
    QTreeWidgetItem *userAlbums;
    QTreeWidgetItem *iconLibrary;
    QListWidget *grid;
    QLabel *notice;
    GalleryTileDelegate *tiles;
    std::vector<MediaAlbum> albums;
    std::vector<MediaAsset> assets;
    QCache<int, QPixmap> thumbnails{384};
    QSet<int> thumbnailRequests;
    int mediaRevision = 0;
    int albumRevision = 0;
    int nextPage = 0;
    bool loading = false;
};
