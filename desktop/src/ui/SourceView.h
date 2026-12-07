#ifndef DESKTOP_SOURCEVIEW_H
#define DESKTOP_SOURCEVIEW_H

#include "../models/Source.h"

#include <vector>
#include <QWidget>

class ApiClient;
class QComboBox;
class QLineEdit;
class QPoint;
class QTreeWidget;

class SourceView final : public QWidget {
public:
    explicit SourceView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateUrlDialog();
    void openCreateDocumentDialog();
    void openCategoriesDialog();

private:
    void showSourceDialog(const Source &source, const QString &importFile = {});
    void rebuildCategoryFilter();
    void rebuildGroups();
    void applyFilters();
    void showContextMenu(const QPoint &position);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *categoryFilter;
    QTreeWidget *sourceTree;
    std::vector<Source> sources;
    std::vector<SourceCategory> categories;
};

#endif // DESKTOP_SOURCEVIEW_H
