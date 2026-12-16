#ifndef DESKTOP_FLASHCARDLISTVIEW_H
#define DESKTOP_FLASHCARDLISTVIEW_H

#include "../models/Flashcard.h"

#include <QWidget>

class ApiClient;
class QComboBox;
class QLineEdit;
class QListWidget;
class QShowEvent;

class FlashcardListView final : public QWidget {
public:
    explicit FlashcardListView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void reload();
    void refreshRetentionFilter();
    void renderCards();
    void applyFilters();
    void showCardMenu(const QPoint &position);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *assignment;
    QComboBox *retentionFilter;
    QListWidget *list;
    std::vector<Flashcard> cards;
    quint64 loadSequence = 0;
};

#endif // DESKTOP_FLASHCARDLISTVIEW_H
