#include "RelationLink.h"

#include "../models/EntityRelation.h"
#include "CalendarEntryLink.h"
#include "DomainNodeLink.h"
#include "IdeaLink.h"
#include "PersonLink.h"
#include "TaskLink.h"

EntryLink *createRelationLink(ApiClient &apiClient, const EntityRelation &relation, QWidget *parent) {
    const auto id = relation.targetId;
    const auto &name = relation.targetName;
    switch (relation.targetKind) {
        case RelationTargetKind::Task: return new TaskLink(apiClient, id, name, parent);
        case RelationTargetKind::Person: return new PersonLink(apiClient, id, name, parent);
        case RelationTargetKind::DomainNode: return DomainNodeLink::createInline(apiClient, id, name, parent);
        case RelationTargetKind::Idea: return new IdeaLink(apiClient, id, name, parent);
        case RelationTargetKind::CalendarEntry: return new CalendarEntryLink(apiClient, id, name, parent);
    }
    Q_UNREACHABLE();
}
