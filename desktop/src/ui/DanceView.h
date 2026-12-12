#ifndef DESKTOP_DANCEVIEW_H
#define DESKTOP_DANCEVIEW_H

#include "../models/Dance.h"

#include <QCache>
#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QWidget>

#include <array>

class ApiClient;
class DanceGrid;
class QBoxLayout;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QScrollArea;
class QToolButton;
class VideoPlayer;
class WorkspaceSplitter;

class DanceView final : public QWidget {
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
    QListWidget *genres;
    QLabel *genreNotice;
    QLabel *styleName;
    QLabel *moveCount;
    QLineEdit *search;
    QComboBox *sortOrder;
    QComboBox *gridSize;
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
    WorkspaceSplitter *splitter;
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
    int detailWidth = 0;
    bool openingEditor = false;
};

#endif // DESKTOP_DANCEVIEW_H
