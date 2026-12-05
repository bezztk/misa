#pragma once

#include <Qt>

inline constexpr int comboBoxCountRole = Qt::UserRole + 1;
inline constexpr auto compactComboBoxProperty = "compactComboBox";

void installWidgetStyle();
