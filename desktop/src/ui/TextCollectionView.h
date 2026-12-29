#ifndef DESKTOP_TEXTCOLLECTIONVIEW_H
#define DESKTOP_TEXTCOLLECTIONVIEW_H

#include "../models/TextEntry.h"

#include <QWidget>
#include <vector>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;

QString textEntryKindName(TextEntryKind kind);

std::optional<TextEntry> showTextEntryDialog(
    QWidget *parent, ApiClient &apiClient, TextEntry entry,
    const std::vector<TextCategory> *categories = nullptr
);

class TextCollectionView final : public QWidget {
    Q_OBJECT

public:
    explicit TextCollectionView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();
    void openCategoriesDialog();

signals:
    void bookTextEntryRequested(const TextEntry &entry);

private:
    void renderCards();
    void showEntryMenu(TextEntry entry, const QPoint &position);
    void openEntryDialog(TextEntry entry);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *kindFilter;
    QComboBox *categoryFilter;
    QLabel *entryCount;
    QScrollArea *scroll;
    std::vector<TextEntry> entries;
    std::vector<TextCategory> categories;
};

#endif // DESKTOP_TEXTCOLLECTIONVIEW_H
