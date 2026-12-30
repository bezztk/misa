BEGIN;

INSERT INTO entity_types (id, name) VALUES (31, 'text_entry');

ALTER TABLE text_entries ADD COLUMN entity_id INT;

WITH entry_entities AS (
    SELECT id AS entry_id, nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id,
           created_at, updated_at
    FROM text_entries
    ORDER BY id
), new_entities AS (
    INSERT INTO entities (id, type_id, created_at, updated_at) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 31, created_at, updated_at FROM entry_entities
    RETURNING id
)
UPDATE text_entries
SET entity_id = mapping.entity_id
FROM entry_entities AS mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE text_entries.id = mapping.entry_id;

ALTER TABLE text_entries
    DROP COLUMN id,
    DROP COLUMN category_id,
    DROP COLUMN kind,
    DROP COLUMN created_at,
    DROP COLUMN updated_at,
    ADD PRIMARY KEY (entity_id),
    ADD FOREIGN KEY (entity_id) REFERENCES entities (id) ON DELETE CASCADE;

DROP TABLE text_categories;
DROP TABLE text_entry_kinds;

COMMIT;
