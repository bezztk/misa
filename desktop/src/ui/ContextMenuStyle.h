#pragma once

#include <Qt>

inline constexpr int comboBoxCountRole = Qt::UserRole + 1;
inline constexpr auto compactComboBoxProperty = "compactComboBox";
inline constexpr auto roundedComboBoxProperty = "roundedComboBox";

void installWidgetStyle();
