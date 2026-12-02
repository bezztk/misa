ALTER TABLE tracks ADD COLUMN metadata jsonb NOT NULL DEFAULT '{}'::jsonb;
