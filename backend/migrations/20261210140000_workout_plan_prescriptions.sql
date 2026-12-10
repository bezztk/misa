ALTER TABLE workout_plan_exercises
    ADD COLUMN prescription varchar(150) NOT NULL DEFAULT '',
    DROP COLUMN set_count,
    DROP COLUMN repetition_count,
    ALTER COLUMN weight_kg DROP DEFAULT,
    ALTER COLUMN weight_kg DROP NOT NULL;
