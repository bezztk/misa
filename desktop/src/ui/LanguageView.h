#ifndef DESKTOP_LANGUAGEVIEW_H
#define DESKTOP_LANGUAGEVIEW_H

#include "../models/Language.h"

#include <QHash>
#include <QList>
#include <QWidget>

class ApiClient;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QScrollArea;
class QTreeWidget;

class LanguageView final : public QWidget {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createExpression();
    void createReplacement();
    void createContext();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void renderNavigation();
    void renderExpressions();
    void addExpressionGroup(QGridLayout &grid, const QString &title, const QList<const Expression *> &entries);
    void arrangeExpressionGroups(int width);
    void refreshReplacements();
    void renderReplacements(const std::vector<ExpressionReplacement> &replacements);
    void showNavigationMenu(const QPoint &position);
    void showContextMenu(LanguageContext context, const QPoint &position);
    void showMeaningMenu(Meaning meaning, const QPoint &position);
    void showExpressionMenu(int id, int meaningId, const QPoint &position);
    void editContext(int id, const QString &name);
    void editMeaning(Meaning meaning);
    void changeAssignment(int id, int meaningId);
    void editExpressionById(int id);
    void editExpression(Expression expression);

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *usageGoalFilter;
    QTreeWidget *navigation;
    QLabel *listMessage;
    QScrollArea *expressionScroll;
    QLabel *replacementMessage;
    QScrollArea *replacementScroll;

    LanguageData data;
    std::vector<QGridLayout *> contextGrids;
    QHash<int, bool> pendingReplacements;
    int requestId = 0;
    int replacementRequestId = 0;
    int expressionColumns = 0;
    bool loading = false;
    bool loaded = false;
    bool createAfterLoad = false;
};

#endif // DESKTOP_LANGUAGEVIEW_H
