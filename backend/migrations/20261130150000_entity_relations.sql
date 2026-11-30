CREATE TABLE entity_relation_types
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO entity_relation_types (id, name) VALUES (1, 'contains');

CREATE TABLE entity_relations
(
    id               integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    source_entity_id integer NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    target_entity_id integer NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    relation_type_id integer NOT NULL REFERENCES entity_relation_types (id),

    UNIQUE (source_entity_id, target_entity_id, relation_type_id)
);
CREATE INDEX idx_entity_relations_target_entity_id ON entity_relations (target_entity_id);

LOCK TABLE context_entities IN ACCESS EXCLUSIVE MODE;

INSERT INTO entity_relations (source_entity_id, target_entity_id, relation_type_id)
SELECT link.goal_id, assignment.entity_id, 1
FROM context_entities link
JOIN context_entities assignment ON assignment.id = link.assignment_id
WHERE link.goal_id IS NOT NULL;

DELETE FROM context_entities WHERE goal_id IS NOT NULL;

ALTER TABLE context_entities
    DROP CONSTRAINT context_entities_link_check,
    DROP COLUMN goal_id,
    DROP COLUMN assignment_id,
    ALTER COLUMN context_id SET NOT NULL,
    ALTER COLUMN entity_id SET NOT NULL;
