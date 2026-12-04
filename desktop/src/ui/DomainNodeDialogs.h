#ifndef DESKTOP_DOMAINNODEDIALOGS_H
#define DESKTOP_DOMAINNODEDIALOGS_H

class ApiClient;
class QWidget;
struct DomainNode;
struct PursuitGoals;

void showDomainNodeEditDialog(QWidget *parent, ApiClient &apiClient, const DomainNode &node);
void showPursuitDialog(QWidget *parent, ApiClient &apiClient, int nodeId, PursuitGoals goals);

#endif // DESKTOP_DOMAINNODEDIALOGS_H
