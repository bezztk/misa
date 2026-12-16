#ifndef DESKTOP_FLASHCARDLISTVIEW_H
#define DESKTOP_FLASHCARDLISTVIEW_H

#include "../models/Flashcard.h"

#include <QWidget>

class ApiClient;
class QComboBox;
class QLineEdit;
class QShowEvent;
class QTableWidget;

class FlashcardListView final : public QWidget {
public:
    explicit FlashcardListView(ApiClient &apiClient, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void reload();
    void applyFilters();
    void showCardMenu(const QPoint &position);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *assignment;
    QTableWidget *table;
    std::vector<Flashcard> cards;
    quint64 loadSequence = 0;
};

#endif // DESKTOP_FLASHCARDLISTVIEW_H
