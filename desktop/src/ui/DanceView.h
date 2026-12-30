#ifndef DESKTOP_DANCEVIEW_H
#define DESKTOP_DANCEVIEW_H

#include "ViewTemplate.h"
#include "../models/Dance.h"

#include <QCache>
#include <QHash>
#include <QPixmap>
#include <QSet>

#include <array>

class ApiClient;
class DanceGrid;
class QBoxLayout;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QScrollArea;
class QToolButton;
class SidebarNavigation;
class VideoPlayer;

class DanceView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit DanceView(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void videoRequested(int assetId, const QString &title);

private:
    struct CameraPanel {
        QWidget *section = nullptr;
        VideoPlayer *player = nullptr;
        QString cameraTitle;
        int assetId = 0;
    };

    struct CardGroup {
        QString type;
        QLabel *heading = nullptr;
        DanceGrid *grid = nullptr;
    };

    void refreshCards();
    void showCardMenu(const QListWidget &grid, const QPoint &position);
    void openDetails(const QListWidgetItem &card);
    void closeDetails();
    void showTempo(int index);
    QPixmap thumbnail(const DanceCard &card);
    void repaintCards();

    ApiClient &apiClient;
    SidebarNavigation *genres;
    QLabel *genreNotice;
    QToolButton *favoritesOnly;
    QToolButton *withTarget;
    QToolButton *openTarget;
    QToolButton *reachedTarget;
    QToolButton *unrated;
    QLabel *cardsNotice;
    QScrollArea *cardScroll;
    std::array<CardGroup, 3> groups;
    std::optional<std::vector<DanceCard>> catalog;
    std::optional<std::vector<DanceMasteryLevel>> masteryLevels;
    QHash<int, QString> genreNames;
    QHash<int, QString> levelNames;
    QScrollArea *detail;
    QComboBox *tempoSelector;
    QLabel *danceName;
    QLabel *danceStyle;
    QLabel *detailNotice;
    QBoxLayout *cameraLayout;
    QToolButton *cameraLayoutToggle;
    CameraPanel frontCamera;
    CameraPanel sideCamera;
    std::vector<DanceTempo> tempos;
    QCache<int, QPixmap> danceThumbnails{256};
    QCache<int, QPixmap> assetThumbnails{256};
    QSet<int> danceThumbnailRequests;
    QSet<int> assetThumbnailRequests;
    quint64 detailRevision = 0;
    int activeDanceEntityId = 0;
    bool openingEditor = false;
};

#endif // DESKTOP_DANCEVIEW_H
