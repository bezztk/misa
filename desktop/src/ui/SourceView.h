#ifndef DESKTOP_SOURCEVIEW_H
#define DESKTOP_SOURCEVIEW_H

#include "../models/Source.h"

#include <vector>
#include <QWidget>

class ApiClient;
class QComboBox;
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
    void openCategoriesDialog();
    void rebuildCategoryFilter();
    void rebuildList();
    void applyFilters();
    void showContextMenu(const QPoint &position);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *categoryFilter;
    QListWidget *list;
    std::vector<Source> sources;
    std::vector<SourceCategory> categories;
};

#endif // DESKTOP_SOURCEVIEW_H
