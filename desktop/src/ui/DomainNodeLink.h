#ifndef DESKTOP_DOMAINNODELINK_H
#define DESKTOP_DOMAINNODELINK_H

#include <QWidget>

#include <vector>

class ApiClient;
struct DomainNode;
struct Task;

class DomainNodeLink final : public QWidget {
    Q_OBJECT

public:
    DomainNodeLink(ApiClient &apiClient, const DomainNode &node, const std::vector<const Task *> &tasks,
                   bool expanded, QWidget *parent);

signals:
    void expandedChanged(bool expanded);
};

#endif // DESKTOP_DOMAINNODELINK_H
