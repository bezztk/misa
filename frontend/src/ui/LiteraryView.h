#ifndef FRONTEND_LITERARYVIEW_H
#define FRONTEND_LITERARYVIEW_H

#include "../models/LiteraryEntry.h"

#include <QWidget>
#include <vector>

class ApiClient;
class QComboBox;
class QLineEdit;
class QScrollArea;

std::optional<LiteraryEntry> showLiteraryEntryDialog(
    QWidget *parent, ApiClient &apiClient, LiteraryEntry entry,
    const std::vector<LiteraryCategory> *categories = nullptr
);

class LiteraryView final : public QWidget {
public:
    explicit LiteraryView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog(LiteraryEntryKind kind);
    void openCategoriesDialog();

private:
    void renderCards();
    void showEntryMenu(LiteraryEntry entry, const QPoint &position);
    void openEntryDialog(LiteraryEntry entry);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *categoryFilter;
    QScrollArea *scroll;
    std::vector<LiteraryEntry> entries;
    std::vector<LiteraryCategory> categories;
};

#endif // FRONTEND_LITERARYVIEW_H
