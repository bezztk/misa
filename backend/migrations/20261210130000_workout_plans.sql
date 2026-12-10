INSERT INTO entity_types (id, name)
VALUES (20, 'workout_plan');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (75, 11, 12, 'workout_plan_id');

INSERT INTO system_routine_types (key, name)
VALUES ('workout', 'Workout');

CREATE TABLE workout_plans
(
    entity_id INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name      varchar(150) NOT NULL
);

CREATE TABLE workout_plan_exercises
(
    workout_plan_id  INT NOT NULL REFERENCES workout_plans (entity_id) ON DELETE CASCADE,
    exercise_id      INT NOT NULL REFERENCES fitness_exercises (entity_id) ON DELETE RESTRICT,
    position         INT NOT NULL CHECK (position > 0),
    set_count        INT NOT NULL DEFAULT 3 CHECK (set_count > 0),
    repetition_count INT NOT NULL DEFAULT 10 CHECK (repetition_count > 0),
    weight_kg        numeric(10, 2) NOT NULL DEFAULT 0 CHECK (weight_kg >= 0),
    PRIMARY KEY (workout_plan_id, exercise_id),
    UNIQUE (workout_plan_id, position) DEFERRABLE INITIALLY IMMEDIATE
);

CREATE INDEX idx_workout_plan_exercises_exercise_id
    ON workout_plan_exercises (exercise_id);

ALTER TABLE routines DROP CONSTRAINT routines_system_routine_type_key_key;
ALTER TABLE routines
    ADD COLUMN workout_plan_id INT UNIQUE REFERENCES workout_plans (entity_id) ON DELETE RESTRICT,
    ADD CONSTRAINT routines_workout_plan_required
        CHECK ((system_routine_type_key IS NOT DISTINCT FROM 'workout') = (workout_plan_id IS NOT NULL));

CREATE UNIQUE INDEX idx_routines_single_system_type
    ON routines (system_routine_type_key) WHERE system_routine_type_key <> 'workout';
