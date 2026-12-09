#ifndef DESKTOP_LANGUAGEVIEW_H
#define DESKTOP_LANGUAGEVIEW_H

#include "../models/Language.h"

#include <QWidget>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QTableWidget;

class LanguageView final : public QWidget {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createExpression();

private:
    void refresh();
    void renderTable();
    void applyFilters();
    void renderDetails();
    QWidget *createDetails(const Expression &expression, bool selected, QWidget *parent);
    void editExpression(Expression expression);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *typeFilter;
    QComboBox *partOfSpeechFilter;
    QComboBox *languageFilter;
    QComboBox *usageGoalFilter;
    QComboBox *favoriteFilter;
    QLabel *listMessage;
    QTableWidget *table;
    QScrollArea *details;

    LanguageData data;
    int requestId = 0;
    bool loading = false;
    bool loaded = false;
    bool createAfterLoad = false;
};

#endif // DESKTOP_LANGUAGEVIEW_H
