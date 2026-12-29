#ifndef DESKTOP_COMMENTUI_H
#define DESKTOP_COMMENTUI_H

#include "../models/Comment.h"

#include <Qt>

#include <vector>

class ApiClient;
class QWidget;

inline constexpr int COMMENT_COUNT_ROLE = Qt::UserRole + 50;
void showCommentsDialog(
    QWidget *parent,
    ApiClient &apiClient,
    int entityId,
    const QString &title,
    std::vector<Comment> &comments
);

#endif // DESKTOP_COMMENTUI_H
