#ifndef FRONTEND_CONTEXTVIEW_H
#define FRONTEND_CONTEXTVIEW_H

#include "../models/Context.h"
#include "../models/DomainNode.h"
#include "../models/Task.h"

#include <QSet>
#include <QWidget>

#include <optional>
#include <vector>

class ApiClient;
class QScrollArea;
class QVBoxLayout;

class ContextView final : public QWidget {
    Q_OBJECT

public:
    explicit ContextView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();

signals:
    void openTaskRequested(int id);
    void openDomainNodeRequested(int id, const QString &title);

private:
    void renderContexts();
    void populateDetails(QVBoxLayout &layout, int contextId);
    void openContextDialog(std::optional<Context> context);

    ApiClient &apiClient;
    QScrollArea *scroll;
    QVBoxLayout *cardsLayout;
    QSet<int> expandedContexts;
    std::vector<Task> tasks;
    std::vector<DomainNode> domainNodes;
};

#endif // FRONTEND_CONTEXTVIEW_H
