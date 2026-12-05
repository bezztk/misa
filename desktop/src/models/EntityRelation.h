#ifndef DESKTOP_ENTITYRELATION_H
#define DESKTOP_ENTITYRELATION_H

#include <QString>

enum class RelationSource { Task, JournalEntry };
enum class RelationTargetKind { Task, Person, DomainNode, Idea, CalendarEntry };

enum class TaskRelationType {
    Contains = 1,
    DependsOn = 2,
    ShouldFollow = 3,
    RelatesTo = 4,
    PartOf = 5,
    Blocks = 6,
    ShouldPrecede = 7
};

struct RelationTarget {
    int id;
    QString name;
    RelationTargetKind kind;
};

struct EntityRelation {
    int id;
    int targetId;
    QString targetName;
    RelationTargetKind targetKind;
    TaskRelationType type;
};

#endif // DESKTOP_ENTITYRELATION_H
