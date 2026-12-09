#ifndef DESKTOP_LANGUAGEVIEW_H
#define DESKTOP_LANGUAGEVIEW_H

#include "../models/Language.h"

#include <QWidget>

#include <optional>

class ApiClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QTableWidget;
class QVBoxLayout;

class LanguageView final : public QWidget {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createExpression();

private:
    void refresh();
    void renderTable();
    void applyFilters(bool refreshDetails = false);
    void loadSelection(bool reload = false, bool edit = false);
    void renderDetails(qint64 relatedCount);
    void addExpressionDetails(QVBoxLayout &layout, QWidget *parent, const Expression &expression);
    void showExpressionMenu(Expression expression, const QPoint &position);
    void showMeaningMenu(Meaning meaning, const QPoint &position);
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
    std::optional<Expression> selectedExpression;
    int requestId = 0;
    int detailRequestId = 0;
    int selectedId = 0;
    bool loading = false;
    bool loaded = false;
    bool createAfterLoad = false;
};

#endif // DESKTOP_LANGUAGEVIEW_H
