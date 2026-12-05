BEGIN;

LOCK TABLE systemtask_routines, systemtask_routine_executions,
    calendar_entries, systemtask_sessions IN ACCESS EXCLUSIVE MODE;

DO $$
BEGIN
    IF EXISTS (SELECT 1 FROM systemtask_routines)
        OR EXISTS (SELECT 1 FROM systemtask_routine_executions)
        OR EXISTS (SELECT 1 FROM calendar_entries WHERE routine_execution_id IS NOT NULL)
        OR EXISTS (SELECT 1 FROM systemtask_sessions WHERE routine_execution_id IS NOT NULL)
    THEN
        RAISE EXCEPTION 'Legacy routine data still exists. Review it before removing legacy routines.';
    END IF;
END;
$$;

ALTER TABLE calendar_entries
    DROP COLUMN routine_execution_id,
    DROP CONSTRAINT calendar_entries_systemtask_id_fkey,
    ADD FOREIGN KEY (systemtask_id) REFERENCES systemtasks (entity_id);

ALTER TABLE systemtask_sessions
    DROP COLUMN routine_execution_id,
    DROP CONSTRAINT systemtask_sessions_systemtask_id_fkey,
    ALTER COLUMN systemtask_id SET NOT NULL,
    ADD FOREIGN KEY (systemtask_id) REFERENCES systemtasks (entity_id) ON DELETE CASCADE;

DROP TABLE systemtask_routine_executions;
DROP TABLE systemtask_routines;
DROP TABLE systemtask_routine_execution_states;

-- Dependent registered objects must be deleted through their entity rows.
ALTER TABLE domain_nodes
    DROP CONSTRAINT domain_nodes_domain_id_fkey,
    DROP CONSTRAINT domain_nodes_parent_id_fkey,
    ADD FOREIGN KEY (domain_id) REFERENCES domains (id),
    ADD FOREIGN KEY (parent_id) REFERENCES domain_nodes (entity_id) DEFERRABLE;

ALTER TABLE flashcards
    DROP CONSTRAINT flashcards_domain_node_id_fkey,
    ADD FOREIGN KEY (domain_node_id) REFERENCES domain_nodes (entity_id);

ALTER TABLE systemtasks
    DROP CONSTRAINT systemtasks_domain_node_id_fkey,
    ADD FOREIGN KEY (domain_node_id) REFERENCES domain_nodes (entity_id);

COMMIT;
