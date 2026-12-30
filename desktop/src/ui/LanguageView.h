#ifndef DESKTOP_LANGUAGEVIEW_H
#define DESKTOP_LANGUAGEVIEW_H

#include "ViewTemplate.h"
#include "../models/Language.h"

#include <QList>

class ApiClient;
class QComboBox;
class QLabel;
class QScrollArea;
class QVBoxLayout;

class LanguageView final : public ViewTemplate {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    void createExpression();
    void createContext();
    void refresh();
    void renderExpressions();
    void addExpressionRows(QVBoxLayout &layout, const QList<const Expression *> &entries);
    void showContextMenu(LanguageContext context, const QPoint &position);
    void showMeaningMenu(Meaning meaning, const QPoint &position);
    void showExpressionMenu(int id, int meaningId, const QPoint &position);
    void editContext(int id, const QString &name);
    void editMeaning(Meaning meaning);
    void changeAssignment(int id, int meaningId);
    void editExpressionById(int id);
    void editExpression(Expression expression);

    ApiClient &apiClient;
    QComboBox *usageGoalFilter;
    QLabel *listMessage;
    QScrollArea *expressionScroll;

    LanguageData data;
    int requestId = 0;
    bool loading = false;
    bool loaded = false;
    bool createAfterLoad = false;
};

#endif // DESKTOP_LANGUAGEVIEW_H
