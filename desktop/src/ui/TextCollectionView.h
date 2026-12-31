#ifndef DESKTOP_TEXTCOLLECTIONVIEW_H
#define DESKTOP_TEXTCOLLECTIONVIEW_H

#include "ViewTemplate.h"
#include "../models/TextEntry.h"

#include <vector>

class ApiClient;
class QScrollArea;
class SidebarNavigation;

std::optional<TextEntry> showTextEntryDialog(QWidget *parent, TextEntry entry);

class TextCollectionView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit TextCollectionView(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void bookTextEntryRequested(const TextEntry &entry);

private:
    void openCreateDialog();
    void refreshPrimaryClassification();
    void renderCards();
    void showEntryMenu(TextEntry entry, const QPoint &position);
    void openEntryDialog(TextEntry entry);

    ApiClient &apiClient;
    SidebarNavigation *navigation;
    QScrollArea *scroll;
    std::vector<TextEntry> entries;
    int classificationRevision = 0;
};

#endif // DESKTOP_TEXTCOLLECTIONVIEW_H
