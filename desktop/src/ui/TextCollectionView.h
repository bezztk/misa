#ifndef DESKTOP_TEXTCOLLECTIONVIEW_H
#define DESKTOP_TEXTCOLLECTIONVIEW_H

#include "ViewTemplate.h"
#include "../models/TextEntry.h"

#include <vector>

class ApiClient;
class QLabel;
class QScrollArea;

std::optional<TextEntry> showTextEntryDialog(QWidget *parent, TextEntry entry);

class TextCollectionView final : public ViewTemplate {
    Q_OBJECT

public:
    explicit TextCollectionView(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void bookTextEntryRequested(const TextEntry &entry);

private:
    void openCreateDialog();
    void renderCards();
    void showEntryMenu(TextEntry entry, const QPoint &position);
    void openEntryDialog(TextEntry entry);

    ApiClient &apiClient;
    QLabel *entryCount;
    QScrollArea *scroll;
    std::vector<TextEntry> entries;
};

#endif // DESKTOP_TEXTCOLLECTIONVIEW_H
