#ifndef DESKTOP_TRACKEDITDIALOG_H
#define DESKTOP_TRACKEDITDIALOG_H

class ApiClient;
class QWidget;
struct TrackEditDetails;

void showTrackEditDialog(QWidget *parent, ApiClient &apiClient, int id, const TrackEditDetails &details);

#endif // DESKTOP_TRACKEDITDIALOG_H
