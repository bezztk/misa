#ifndef DESKTOP_DANCEVIEW_H
#define DESKTOP_DANCEVIEW_H

#include "../models/Dance.h"

#include <QCache>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class DanceVideoPlayer;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QScrollArea;
class QTabBar;
class WorkspaceSplitter;

class DanceView final : public QWidget {
public:
    explicit DanceView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void loadCards();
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
    QTabBar *tabs;
    QLabel *danceName;
    QLabel *tempoLabel;
    QLabel *detailNotice;
    DanceVideoPlayer *frontPlayer;
    DanceVideoPlayer *sidePlayer;
    std::vector<DanceTempo> tempos;
    QCache<int, QPixmap> thumbnails{256};
    QSet<int> thumbnailRequests;
    quint64 cardsRevision = 0;
    quint64 detailRevision = 0;
    int activeDanceId = 0;
    int detailWidth = 0;
};

#endif // DESKTOP_DANCEVIEW_H
