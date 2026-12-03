INSERT INTO entity_relation_types (id, name)
VALUES (2, 'depends_on'),
       (3, 'should_follow'),
       (4, 'relates_to');

ALTER TABLE entity_relations
    ADD CONSTRAINT entity_relations_distinct_entities CHECK (source_entity_id <> target_entity_id),
    ADD CONSTRAINT entity_relations_relates_to_order CHECK (
        relation_type_id <> 4 OR source_entity_id < target_entity_id
    );
