BEGIN;

INSERT INTO entity_types (id, name) VALUES (30, 'source');

ALTER TABLE sources ADD COLUMN entity_id INT;

WITH source_entities AS (
    SELECT id AS source_id, nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id
    FROM sources
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 30 FROM source_entities
    RETURNING id
)
UPDATE sources
SET entity_id = mapping.entity_id
FROM source_entities AS mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE sources.id = mapping.source_id;

ALTER TABLE sources
    ALTER COLUMN entity_id SET NOT NULL,
    ADD UNIQUE (entity_id),
    ADD FOREIGN KEY (entity_id) REFERENCES entities (id) ON DELETE CASCADE,
    DROP COLUMN category_id;

DROP TABLE source_categories;

COMMIT;
