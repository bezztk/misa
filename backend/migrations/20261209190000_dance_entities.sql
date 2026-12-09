BEGIN;

INSERT INTO entity_types (id, name)
VALUES (18, 'dance');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (69, 18, 1, 'name'),
       (70, 18, 2, 'is_favorite'),
       (71, 18, 3, 'current_level_id'),
       (72, 18, 4, 'target_level_id'),
       (73, 18, 5, 'notes');

CREATE TABLE dance_mastery_levels
(
    id          INT PRIMARY KEY,
    name        text NOT NULL UNIQUE,
    description text NOT NULL
);

INSERT INTO dance_mastery_levels (id, name, description)
VALUES (0, 'Ungeübt', 'Bewegung noch nicht erlernt.'),
       (1, 'Nachahmend', 'Ausführung mithilfe einer visuellen Vorlage.'),
       (2, 'Selbstständig', 'Ausführung ohne Vorlage, aber noch unsicher.'),
       (3, 'Sicher', 'Kontrollierte, präzise und rhythmische Ausführung.'),
       (4, 'Routiniert', 'Flüssige, weitgehend automatisierte Ausführung.'),
       (5, 'Intuitiv', 'Freie Variation, Anpassung und Kombination mit anderen Bewegungen.');

ALTER TABLE dances
    ADD COLUMN entity_id INT REFERENCES entities (id) ON DELETE CASCADE,
    ADD COLUMN is_favorite BOOLEAN NOT NULL DEFAULT FALSE,
    ADD COLUMN current_level_id INT NOT NULL DEFAULT 0 REFERENCES dance_mastery_levels (id),
    ADD COLUMN target_level_id INT REFERENCES dance_mastery_levels (id),
    ADD COLUMN notes text;

WITH dance_entities AS (
    SELECT id AS dance_id, nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id
    FROM dances
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 18 FROM dance_entities
    RETURNING id
)
UPDATE dances
SET entity_id = mapping.entity_id
FROM dance_entities mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE dances.id = mapping.dance_id;

-- Old dance IDs can overlap with the new entity IDs during the reassignment.
ALTER TABLE dance_recordings
    DROP CONSTRAINT dance_recordings_dance_id_fkey,
    DROP CONSTRAINT dance_recordings_dance_id_dancer_code_music_code_key;

UPDATE dance_recordings recording
SET dance_id = dance.entity_id
FROM dances dance
WHERE recording.dance_id = dance.id;

ALTER TABLE dances
    DROP COLUMN id,
    ADD PRIMARY KEY (entity_id);

ALTER TABLE dance_recordings
    ADD FOREIGN KEY (dance_id) REFERENCES dances (entity_id) ON DELETE CASCADE,
    ADD UNIQUE (dance_id, dancer_code, music_code);

COMMIT;
