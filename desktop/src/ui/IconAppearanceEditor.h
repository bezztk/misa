#pragma once

#include "../models/IconAppearance.h"

#include <QWidget>

class ApiClient;
class QPushButton;

class IconAppearanceEditor final : public QWidget {
public:
    IconAppearanceEditor(ApiClient &apiClient, IconAppearance appearance, QWidget *parent = nullptr);

    const IconAppearance &appearance() const { return current; }

private:
    void refresh();

    IconAppearance current;
    QPushButton *chooseIcon;
    QPushButton *chooseColor;
    QPushButton *resetColor;
};
