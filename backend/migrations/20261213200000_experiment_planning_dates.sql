BEGIN;

ALTER TABLE experiments
    DROP COLUMN motivation,
    DROP COLUMN observation_criteria,
    ALTER COLUMN planned_start_date SET NOT NULL,
    ALTER COLUMN planned_end_date SET NOT NULL;

COMMIT;
