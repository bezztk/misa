BEGIN;

INSERT INTO entity_types (id, name)
VALUES (19, 'fitness_exercise');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (74, 19, 1, 'name');

INSERT INTO media_albums (name, is_system, system_key)
VALUES ('Fitnessübungen', TRUE, 'fitness_exercises');

CREATE TABLE fitness_body_parts
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_equipment
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_muscles
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_exercises
(
    entity_id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name                 text NOT NULL,
    body_part_id         INT NOT NULL REFERENCES fitness_body_parts (id),
    equipment_id         INT NOT NULL REFERENCES fitness_equipment (id),
    target_id            INT NOT NULL REFERENCES fitness_muscles (id),
    muscle_group_id      INT NOT NULL REFERENCES fitness_muscles (id),
    instruction_steps    TEXT[] NOT NULL,
    image_media_asset_id INT NOT NULL REFERENCES media_assets (id) ON DELETE RESTRICT,
    gif_media_asset_id   INT NOT NULL REFERENCES media_assets (id) ON DELETE RESTRICT,
    media_id             text NOT NULL UNIQUE
);

CREATE TABLE fitness_exercise_secondary_muscles
(
    exercise_id INT NOT NULL REFERENCES fitness_exercises (entity_id) ON DELETE CASCADE,
    muscle_id   INT NOT NULL REFERENCES fitness_muscles (id),
    PRIMARY KEY (exercise_id, muscle_id)
);
CREATE INDEX idx_fitness_exercise_secondary_muscles_muscle_id
    ON fitness_exercise_secondary_muscles (muscle_id);

COMMIT;
