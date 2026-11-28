ALTER TABLE routine_executions
    DROP COLUMN version_group_id,
    DROP COLUMN routine_entity_id,
    ADD FOREIGN KEY (routine_id) REFERENCES routines (id) ON DELETE CASCADE;

ALTER TABLE routines DROP CONSTRAINT routines_id_entity_id_key;

ALTER TABLE entity_field_versions DROP COLUMN version_group_id;
