#pragma once

#include "../models/Fitness.h"

#include <QWidget>

class ApiClient;
class QLabel;
class QPushButton;
class QTableWidget;

class BodyProgressView final : public QWidget {
    Q_OBJECT

public:
    explicit BodyProgressView(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void videoRequested(int assetId, const QString &title);

private:
    void loadMeasurements();
    void editMeasurement(BodyMeasurement measurement);
    void deleteSelectedMeasurement();
    void updateActions();

    ApiClient &apiClient;
    std::vector<BodyMeasurement> measurements;
    QTableWidget *table;
    QLabel *notice;
    QPushButton *create;
    QPushButton *edit;
    QPushButton *remove;
    bool loading = false;
};
