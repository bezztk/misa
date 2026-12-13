#ifndef DESKTOP_DECISIONJOURNALVIEW_H
#define DESKTOP_DECISIONJOURNALVIEW_H

#include <QJsonObject>
#include <QSet>
#include <QStringList>
#include <QWidget>

#include <functional>

class ApiClient;
class DecisionJournalForm;
class QLabel;
class QListWidget;
class QMenu;
class QPushButton;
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
    void showForecasts(QVBoxLayout &layout, const QJsonArray &forecasts, bool recorded);
    void editDraft(const QJsonObject &decision);
    void recordDecision(const QJsonObject &decision);
    void editStatus(const QJsonObject &decision);
    void editChild(const QString &section, const QJsonObject &entry = {}, bool evaluate = false);
    void removeChild(const QString &section, int id);
    void openForm(const QString &title, const QString &path, const QByteArray &method,
                  const std::function<void(DecisionJournalForm &)> &setup,
                  const QStringList &required = {}, bool refreshList = false);

    ApiClient &apiClient;
    QStackedWidget *pages;
    QWidget *overview;
    QWidget *detail;
    QListWidget *list;
    QLabel *listMessage;
    QLabel *heading;
    QLabel *statusLabel;
    QLabel *detailMessage;
    QPushButton *recordButton;
    QToolButton *actionsButton;
    QMenu *actionsMenu;
    QScrollArea *detailScroll;
    QJsonObject currentDecision;
    int currentId = 0;
    int expandedAlternativeId = 0;
    QSet<int> expandedForecasts;
    quint64 listRequest = 0;
    quint64 detailRequest = 0;
};

#endif // DESKTOP_DECISIONJOURNALVIEW_H
