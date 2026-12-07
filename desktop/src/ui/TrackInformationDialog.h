#ifndef DESKTOP_TRACKINFORMATIONDIALOG_H
#define DESKTOP_TRACKINFORMATIONDIALOG_H

#include <QDialog>
#include <QTimer>

class ApiClient;
class QScrollArea;
struct TrackEditDetails;

class TrackInformationDialog final : public QDialog {
public:
    TrackInformationDialog(ApiClient &apiClient, int id, const TrackEditDetails &details, QWidget *parent = nullptr);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void fitContents();
    void reject() override;

    QScrollArea *scroll;
    QTimer fitTimer;
    quint64 genreStatisticsRevision = 0;
};

#endif // DESKTOP_TRACKINFORMATIONDIALOG_H
