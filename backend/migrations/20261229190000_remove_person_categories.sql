BEGIN;

ALTER TABLE persons DROP COLUMN category_id;
DROP TABLE person_categories;

DELETE FROM entity_field_versions WHERE field_id = 49;
DELETE FROM entity_fields WHERE id = 49;

COMMIT;
