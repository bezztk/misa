#ifndef DESKTOP_CONTEXTLINK_H
#define DESKTOP_CONTEXTLINK_H

#include <QWidget>

class ApiClient;
struct Context;

class ContextLink final : public QWidget {
public:
    ContextLink(ApiClient &apiClient, const Context &context, QWidget *parent, bool showCategoryIcon = true);
};

#endif // DESKTOP_CONTEXTLINK_H
