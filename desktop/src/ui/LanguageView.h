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
class QTreeWidget;

class LanguageView final : public QWidget {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createExpression();
    void createContext();

private:
    void refresh();
    void renderNavigation();
    void renderTable();
    void applyFilters(bool refreshDetails = false);
    void loadSelection(bool reload = false, bool edit = false);
    void renderDetails(const Expression &expression);
    void showNavigationMenu(QTreeWidget &tree, const QPoint &position);
    void showTableMenu(const QPoint &position);
    void showContextMenu(LanguageContext context, const QPoint &position);
    void showMeaningMenu(Meaning meaning, const QPoint &position);
    void showExpressionMenu(int id, int meaningId, const QPoint &position);
    void editContext(int id, const QString &name);
    void editMeaning(Meaning meaning);
    void changeAssignment(int id, int meaningId);
    void editExpression(Expression expression);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *typeFilter;
    QComboBox *partOfSpeechFilter;
    QComboBox *languageFilter;
    QComboBox *usageGoalFilter;
    QComboBox *favoriteFilter;
    QTreeWidget *quickNavigation;
    QTreeWidget *contextTree;
    QLabel *listTitle;
    QLabel *listMessage;
    QTreeWidget *table;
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
