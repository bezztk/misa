#ifndef DESKTOP_FLASHCARDLISTVIEW_H
#define DESKTOP_FLASHCARDLISTVIEW_H

#include "../models/Flashcard.h"

#include <QWidget>

class ApiClient;
class QAbstractScrollArea;
class QComboBox;
class QListWidget;
class QShowEvent;

class FlashcardListView final : public QWidget {
    Q_OBJECT

public:
    explicit FlashcardListView(ApiClient &apiClient, QWidget *parent = nullptr);
    QWidget &filterWidget() const;
    QAbstractScrollArea *scrollArea() const;
    void setSearchText(const QString &text);
    int visibleCardCount() const { return shownCards; }

signals:
    void visibleCardCountChanged();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void reload();
    void refreshRetentionFilter();
    void renderCards();
    void applyFilters();
    void showCardMenu(const QPoint &position);

    ApiClient &apiClient;
    QWidget *filters;
    QComboBox *retentionFilter;
    QString searchQuery;
    QListWidget *list;
    std::vector<Flashcard> cards;
    int shownCards = 0;
    quint64 loadSequence = 0;
};

#endif // DESKTOP_FLASHCARDLISTVIEW_H
