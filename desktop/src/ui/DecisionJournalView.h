#ifndef DESKTOP_DECISIONJOURNALVIEW_H
#define DESKTOP_DECISIONJOURNALVIEW_H

#include <QJsonObject>
#include <QStringList>
#include <QWidget>

#include <functional>

class ApiClient;
class DecisionJournalForm;
class QLabel;
class QListWidget;
class QTabWidget;

class DecisionJournalView final : public QWidget {
public:
    explicit DecisionJournalView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showOverview();
    void createDecision();

private:
    void loadList();
    void showCommentMenu(const QPoint &position);
    void loadDecision(int id);
    void showDecision(const QJsonObject &decision);
    void clearDecision(const QString &message);
    void editDraft(const QJsonObject &decision, bool record);
    void editStatus(const QJsonObject &decision);
    void editChild(const QString &section, const QJsonObject &entry = {}, bool evaluate = false);
    void removeChild(const QString &section, int id);
    void openForm(const QString &title, const QString &path, const QByteArray &method,
                  const std::function<void(DecisionJournalForm &)> &setup,
                  const QStringList &required = {}, bool refreshList = false);

    ApiClient &apiClient;
    QListWidget *list;
    QLabel *listMessage;
    QWidget *detail;
    QLabel *heading;
    QLabel *detailMessage;
    QTabWidget *tabs;
    int currentId = 0;
    int currentTab = 0;
    quint64 listRequest = 0;
    quint64 detailRequest = 0;
};

#endif // DESKTOP_DECISIONJOURNALVIEW_H
