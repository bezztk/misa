#ifndef DESKTOP_EXPERIMENTVIEW_H
#define DESKTOP_EXPERIMENTVIEW_H

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>

class ApiClient;
class QLabel;
class QScrollArea;
class QTimer;

class ExperimentView final : public QWidget {
public:
    explicit ExperimentView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void createExperiment();

private:
    enum class Form { Create, Plan, Evaluation };

    void showCards(const QJsonArray &experiments);
    QWidget *createCard(const QJsonObject &experiment, QWidget *parent);
    void showCardMenu(const QJsonObject &experiment, const QPoint &position);
    void openForm(Form form, const QJsonObject &experiment = {});
    void deleteExperiment(int id);
    void openComments(int id, const QString &title);
    void showMessage(const QString &message);

    ApiClient &apiClient;
    QLabel *listMessage;
    QScrollArea *scroll;
    QTimer *timer;
    QJsonArray currentExperiments;
    QDateTime nextStatusChange;
    quint64 listRequest = 0;
};

#endif // DESKTOP_EXPERIMENTVIEW_H
