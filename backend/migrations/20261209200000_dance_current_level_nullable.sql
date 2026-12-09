BEGIN;

ALTER TABLE dances
    ALTER COLUMN current_level_id DROP DEFAULT,
    ALTER COLUMN current_level_id DROP NOT NULL;

COMMIT;
