#ifndef DESKTOP_RELATIONLINK_H
#define DESKTOP_RELATIONLINK_H

class ApiClient;
class EntryLink;
class QWidget;
struct EntityRelation;

EntryLink *createRelationLink(ApiClient &apiClient, const EntityRelation &relation, QWidget *parent);

#endif // DESKTOP_RELATIONLINK_H
