#ifndef DESKTOP_SOURCEVIEW_H
#define DESKTOP_SOURCEVIEW_H

#include "../models/Source.h"

#include <vector>
#include <QWidget>

class ApiClient;
class QLineEdit;
class QListWidget;
class QPoint;

class SourceView final : public QWidget {
public:
    explicit SourceView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateUrlDialog();
    void openCreateDocumentDialog();

private:
    void showSourceDialog(const Source &source, const QString &importFile = {});
    void rebuildList();
    void applySearch();
    void showContextMenu(const QPoint &position);

    ApiClient &apiClient;
    QLineEdit *search;
    QListWidget *sourceList;
    std::vector<Source> sources;
};

#endif // DESKTOP_SOURCEVIEW_H
