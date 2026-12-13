#ifndef DESKTOP_DECISIONJOURNALVIEW_H
#define DESKTOP_DECISIONJOURNALVIEW_H

#include <QJsonObject>
#include <QWidget>

#include <functional>

class ApiClient;
class DecisionJournalForm;
class QLabel;
class QListWidget;
class QMenu;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

class DecisionJournalView final : public QWidget {
public:
    explicit DecisionJournalView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showOverview();
    void createDecision();

private:
    void loadList();
    void showCommentMenu(const QPoint &position);
    void openComments(int id, const QString &title);
    void loadDecision(int id);
    void showDecision(const QJsonObject &decision);
    void showAlternatives(QVBoxLayout &layout, const QJsonArray &alternatives, bool recorded, int chosenId);
    void showForecasts(QVBoxLayout &layout, const QJsonArray &forecasts);
    void editDraft(const QJsonObject &decision);
    void recordDecision(const QJsonObject &decision);
    void editStatus(const QJsonObject &decision);
    void editChild(const QString &section, const QJsonObject &entry = {});
    void removeChild(const QString &section, int id);
    void openForm(const QString &title, const QString &path, const QByteArray &method,
                  const std::function<void(DecisionJournalForm &)> &setup,
                  const QString &requiredField = {}, bool refreshList = false);

    ApiClient &apiClient;
    QStackedWidget *pages;
    QWidget *overview;
    QWidget *detail;
    QListWidget *list;
    QLabel *listMessage;
    QLabel *heading;
    QLabel *statusLabel;
    QLabel *detailMessage;
    QToolButton *actionsButton;
    QMenu *actionsMenu;
    QScrollArea *detailScroll;
    int currentId = 0;
    int expandedAlternativeId = 0;
    quint64 listRequest = 0;
    quint64 detailRequest = 0;
};

#endif // DESKTOP_DECISIONJOURNALVIEW_H
