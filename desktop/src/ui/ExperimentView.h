#ifndef DESKTOP_EXPERIMENTVIEW_H
#define DESKTOP_EXPERIMENTVIEW_H

#include <QJsonObject>
#include <QWidget>

class ApiClient;
class QLabel;
class QListWidget;
class QMenu;
class QProgressBar;
class QScrollArea;
class QStackedWidget;
class QToolButton;

class ExperimentView final : public QWidget {
public:
    explicit ExperimentView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showOverview();
    void createExperiment();

private:
    enum class Form { Create, Plan, Complete, Evaluation };

    void loadList();
    void loadDetail(int id);
    void showDetail(const QJsonObject &experiment);
    void updateProgress();
    void openForm(Form form);
    void runAction(const QString &action);
    void openComments(int id, const QString &title);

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
    QProgressBar *progressBar = nullptr;
    QLabel *durationLabel = nullptr;
    QJsonObject currentExperiment;
    int currentId = 0;
    quint64 listRequest = 0;
    quint64 detailRequest = 0;
    bool listHasProgress = false;
};

#endif // DESKTOP_EXPERIMENTVIEW_H
