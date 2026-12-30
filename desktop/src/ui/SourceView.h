#ifndef DESKTOP_SOURCEVIEW_H
#define DESKTOP_SOURCEVIEW_H

#include "ViewTemplate.h"
#include "../models/Source.h"

#include <vector>

class ApiClient;
class QListWidget;
class QPoint;

class SourceView final : public ViewTemplate {
public:
    explicit SourceView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateUrlDialog();
    void openCreateDocumentDialog();

private:
    void showSourceDialog(const Source &source, const QString &importFile = {});
    void rebuildList();
    void applySearch(const QString &text);
    void showContextMenu(const QPoint &position);

    ApiClient &apiClient;
    QListWidget *sourceList;
    std::vector<Source> sources;
};

#endif // DESKTOP_SOURCEVIEW_H
