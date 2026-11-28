#pragma once

#include <Qt>

class QIcon;

inline constexpr int comboBoxCountRole = Qt::UserRole + 1;

void installWidgetStyle();
QIcon contextMenuDeleteIcon();
