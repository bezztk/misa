ALTER TABLE routines ALTER COLUMN estimated_duration_minutes DROP NOT NULL;

INSERT INTO system_routine_types (key, name)
VALUES ('ideas', 'Gedanken prüfen'),
       ('learning', 'Mit Lernkarten lernen'),
       ('media', 'Filme und Serien schauen');
