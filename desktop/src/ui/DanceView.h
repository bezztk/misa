#ifndef DESKTOP_DANCEVIEW_H
#define DESKTOP_DANCEVIEW_H

#include "../models/Dance.h"

#include <QCache>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QScrollArea;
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

    void loadCards();
    void showCardMenu(const QPoint &position);
    void openDetails(const QListWidgetItem &card);
    void closeDetails();
    void showTempo(int index);
    QPixmap thumbnail(int assetId);

    ApiClient &apiClient;
    QListWidget *genres;
    QListWidget *cards;
    QLabel *genreNotice;
    QLabel *cardsNotice;
    WorkspaceSplitter *splitter;
    QScrollArea *detail;
    QComboBox *tempoSelector;
    QLabel *danceName;
    QLabel *detailNotice;
    CameraPanel frontCamera;
    CameraPanel sideCamera;
    std::vector<DanceTempo> tempos;
    QCache<int, QPixmap> thumbnails{256};
    QSet<int> thumbnailRequests;
    quint64 cardsRevision = 0;
    quint64 detailRevision = 0;
    int activeDanceEntityId = 0;
    int detailWidth = 0;
    bool openingEditor = false;
};

#endif // DESKTOP_DANCEVIEW_H
