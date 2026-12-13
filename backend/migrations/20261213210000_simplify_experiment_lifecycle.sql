BEGIN;

ALTER TABLE experiments RENAME COLUMN planned_start_date TO start_date;
ALTER TABLE experiments RENAME COLUMN planned_end_date TO end_date;

ALTER TABLE experiments
    ALTER COLUMN status SET DEFAULT 'open',
    DROP COLUMN started_at,
    DROP COLUMN ended_at,
    DROP COLUMN evaluated_at,
    DROP COLUMN deviations,
    DROP COLUMN insights,
    DROP COLUMN consequences;

UPDATE experiments SET status = 'open' WHERE status IN ('planned', 'active', 'evaluating');

ALTER TABLE experiments ADD CONSTRAINT experiments_status_check
    CHECK (status IN ('open', 'completed', 'cancelled'));

COMMIT;
