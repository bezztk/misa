#ifndef DESKTOP_TRACKINFORMATIONDIALOG_H
#define DESKTOP_TRACKINFORMATIONDIALOG_H

#include <QDialog>

class ApiClient;
struct TrackEditDetails;

class TrackInformationDialog final : public QDialog {
public:
    TrackInformationDialog(ApiClient &apiClient, int id, const TrackEditDetails &details, QWidget *parent = nullptr);

private:
    void reject() override;
};

#endif // DESKTOP_TRACKINFORMATIONDIALOG_H
