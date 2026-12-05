BEGIN;

INSERT INTO entity_relation_types (id, name) VALUES (5, 'contributes_to');

DELETE FROM entity_relations relation
USING goals goal
WHERE relation.source_entity_id = goal.entity_id AND relation.relation_type_id = 1
  AND NOT EXISTS (
      SELECT 1
      FROM context_entities assignment
      WHERE assignment.context_id = goal.context_id
        AND assignment.entity_id = COALESCE(
            (SELECT domain_node_id FROM systemtasks WHERE entity_id = relation.target_entity_id),
            relation.target_entity_id
        )
  );

UPDATE entity_relations relation
SET source_entity_id = relation.target_entity_id,
    target_entity_id = relation.source_entity_id,
    relation_type_id = 5
FROM goals goal
WHERE relation.source_entity_id = goal.entity_id AND relation.relation_type_id = 1;

COMMIT;
