#ifndef DESKTOP_TEXTCOLLECTIONVIEW_H
#define DESKTOP_TEXTCOLLECTIONVIEW_H

#include "../models/TextEntry.h"

#include <QWidget>
#include <vector>

class ApiClient;
class QLabel;
class QLineEdit;
class QScrollArea;

std::optional<TextEntry> showTextEntryDialog(QWidget *parent, TextEntry entry);

class TextCollectionView final : public QWidget {
    Q_OBJECT

public:
    explicit TextCollectionView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();

signals:
    void bookTextEntryRequested(const TextEntry &entry);

private:
    void renderCards();
    void showEntryMenu(TextEntry entry, const QPoint &position);
    void openEntryDialog(TextEntry entry);

    ApiClient &apiClient;
    QLineEdit *search;
    QLabel *entryCount;
    QScrollArea *scroll;
    std::vector<TextEntry> entries;
};

#endif // DESKTOP_TEXTCOLLECTIONVIEW_H
