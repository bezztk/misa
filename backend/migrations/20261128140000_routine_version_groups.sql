INSERT INTO entity_types (id, name) VALUES (11, 'routine');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (22, 11, 1, 'name'),
       (23, 11, 2, 'recurrence_rule'),
       (24, 11, 3, 'start_at'),
       (25, 11, 4, 'end_on'),
       (26, 11, 5, 'max_occurrences'),
       (27, 11, 6, 'estimated_duration_minutes'),
       (28, 11, 7, 'is_active'),
       (29, 11, 8, 'system_routine_type_key');

ALTER TABLE entity_field_versions
    ADD COLUMN version_group_id integer,
    ADD FOREIGN KEY (entity_id, version_group_id) REFERENCES entity_field_versions (entity_id, version);

ALTER TABLE routines ADD COLUMN entity_id integer;

WITH routine_entities AS (
    SELECT id AS routine_id, nextval(pg_get_serial_sequence('entities', 'id'))::integer AS entity_id
    FROM routines
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 11 FROM routine_entities
    RETURNING id
)
UPDATE routines routine
SET entity_id = mapping.entity_id
FROM routine_entities mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE routine.id = mapping.routine_id;

ALTER TABLE routines
    ALTER COLUMN entity_id SET NOT NULL,
    ADD UNIQUE (entity_id),
    ADD UNIQUE (id, entity_id),
    ADD FOREIGN KEY (entity_id) REFERENCES entities (id) ON DELETE CASCADE;

INSERT INTO entity_field_versions (entity_id, version, field_id, old_value, new_value, version_group_id)
SELECT routine.entity_id, 1 + row_number() OVER (PARTITION BY routine.id ORDER BY field.id),
       field.id, 'null'::jsonb, field.value, 2
FROM routines routine
CROSS JOIN LATERAL (VALUES
    (22, to_jsonb(routine.name)),
    (23, to_jsonb(routine.recurrence_rule)),
    (24, to_jsonb(routine.start_at)),
    (25, to_jsonb(routine.end_on)),
    (26, to_jsonb(routine.max_occurrences)),
    (27, to_jsonb(routine.estimated_duration_minutes)),
    (28, to_jsonb(routine.is_active)),
    (29, to_jsonb(routine.system_routine_type_key))
) AS field(id, value)
WHERE field.value IS NOT NULL;

UPDATE entities entity
SET version = (SELECT max(version) FROM entity_field_versions WHERE entity_id = entity.id)
WHERE entity.type_id = 11;

ALTER TABLE routine_executions
    ADD COLUMN routine_entity_id integer,
    ADD COLUMN version_group_id integer;

UPDATE routine_executions execution SET routine_entity_id = routine.entity_id
FROM routines routine WHERE routine.id = execution.routine_id;

ALTER TABLE routine_executions
    ALTER COLUMN routine_entity_id SET NOT NULL,
    DROP CONSTRAINT routine_executions_routine_id_fkey,
    ADD FOREIGN KEY (routine_id, routine_entity_id) REFERENCES routines (id, entity_id) ON DELETE CASCADE,
    ADD FOREIGN KEY (routine_entity_id, version_group_id) REFERENCES entity_field_versions (entity_id, version);
