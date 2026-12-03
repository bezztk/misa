ALTER TABLE routines
    ALTER COLUMN recurrence_rule DROP NOT NULL,
    ADD COLUMN flexible_period text,
    ADD COLUMN occurrences_per_period INT,
    ADD COLUMN expiration_policy text NOT NULL DEFAULT 'Never',
    ADD CHECK (expiration_policy IN ('OnNextOccurrence', 'OnWindowEnd', 'Never')),
    ADD CHECK ((recurrence_rule IS NOT NULL AND flexible_period IS NULL AND occurrences_per_period IS NULL)
        OR (recurrence_rule IS NULL AND flexible_period IS NOT NULL
            AND flexible_period IN ('Daily', 'Weekly', 'Monthly')
            AND occurrences_per_period IS NOT NULL AND occurrences_per_period > 0
            AND estimated_duration_minutes IS NOT NULL AND max_occurrences IS NULL));

ALTER TABLE routine_executions
    DROP CONSTRAINT routine_executions_routine_id_scheduled_at_key,
    ALTER COLUMN scheduled_at DROP NOT NULL,
    ADD COLUMN window_start timestamptz NOT NULL,
    ADD COLUMN window_end timestamptz NOT NULL,
    ADD COLUMN slot INT NOT NULL,
    ADD COLUMN has_next_occurrence boolean NOT NULL,
    ADD UNIQUE (routine_id, window_start, slot),
    ADD CHECK (window_start < window_end),
    ADD CHECK (slot >= 0 AND (slot > 0 OR scheduled_at IS NOT NULL)),
    ADD CHECK (scheduled_at IS NULL OR (scheduled_at >= window_start AND scheduled_at < window_end));

ALTER TABLE calendar_entries DROP COLUMN standalone_routine_execution_id;

ALTER TABLE systemtasks
    ADD COLUMN routine_execution_id INT UNIQUE REFERENCES routine_executions (id);

INSERT INTO systemtask_states (id, name, display_name) VALUES (5, 'expired', 'Abgelaufen');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (51, 11, 9, 'flexible_period'),
       (52, 11, 10, 'occurrences_per_period'),
       (53, 11, 11, 'expiration_policy');
