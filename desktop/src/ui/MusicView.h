#ifndef DESKTOP_MUSICVIEW_H
#define DESKTOP_MUSICVIEW_H

#include <QWidget>

class ApiClient;
class QListWidget;

class MusicView final : public QWidget {
public:
    explicit MusicView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void openImportDialog();

private:
    ApiClient &apiClient;
    QListWidget *list;
    quint64 loadRevision = 0;
};

#endif // DESKTOP_MUSICVIEW_H
