#pragma once

#include "../models/Tag.h"

#include <QWidget>

class ApiClient;
class QLabel;
class QPushButton;
class QScrollArea;

class SettingsView final : public QWidget {
public:
    explicit SettingsView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    void loadTags();
    void showTagSections();
    void editTag(TagListItem tag);

    ApiClient &apiClient;
    QScrollArea *scroll;
    QPushButton *createButton;
    QPushButton *retryButton;
    QLabel *status;
    TagCatalog catalog;
};
