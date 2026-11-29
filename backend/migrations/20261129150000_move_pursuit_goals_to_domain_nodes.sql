ALTER TABLE domain_nodes
    ADD COLUMN pursuit_knowledge_level_id integer REFERENCES knowledge_levels (id),
    ADD COLUMN pursuit_completeness_level_id integer REFERENCES document_completeness_levels (id),
    ADD COLUMN pursuit_flashcard_status_id integer REFERENCES document_flashcard_statuses (id),
    ADD COLUMN pursuit_verification_status_id integer REFERENCES document_verification_statuses (id),
    ADD COLUMN pursuit_verification_level_id integer REFERENCES document_verification_levels (id);

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (30, 1, 7, 'pursuit_knowledge_level_id'),
       (31, 1, 8, 'pursuit_completeness_level_id'),
       (32, 1, 9, 'pursuit_flashcard_status_id'),
       (33, 1, 10, 'pursuit_verification_status_id'),
       (34, 1, 11, 'pursuit_verification_level_id');

DROP TABLE pursuit_requirements;
DROP TABLE pursuits;
DROP TABLE pursuit_requirement_types;
DROP TABLE progression_stages;
DROP TABLE progressions;

DELETE FROM entities WHERE type_id IN (3, 4);
DELETE FROM entity_fields WHERE entity_type_id IN (3, 4);
DELETE FROM entity_types WHERE id IN (3, 4);
