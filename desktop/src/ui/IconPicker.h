#pragma once

#include <QIcon>
#include <QSize>

#include <optional>

class ApiClient;
class QWidget;

inline constexpr QSize iconLibraryCell{84, 84};
inline constexpr QSize iconLibraryPreview{56, 56};

struct IconSelection {
    int id;
    QIcon icon;
};

std::optional<IconSelection> pickIcon(ApiClient &apiClient, QWidget *parent, int currentId);
