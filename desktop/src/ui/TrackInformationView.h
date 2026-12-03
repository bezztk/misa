#ifndef DESKTOP_TRACKINFORMATIONVIEW_H
#define DESKTOP_TRACKINFORMATIONVIEW_H

#include <QWidget>

class ApiClient;
struct TrackEditDetails;

class TrackInformationView final : public QWidget {
    Q_OBJECT

public:
    TrackInformationView(ApiClient &apiClient, int id, const TrackEditDetails &details, QWidget *parent = nullptr);

signals:
    void finished();
};

#endif // DESKTOP_TRACKINFORMATIONVIEW_H
