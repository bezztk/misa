CREATE TABLE track_variants
(
    id   integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO track_variants (name)
VALUES ('Remix'),
       ('Verlangsamt'),
       ('Beschleunigt'),
       ('Nightcore'),
       ('Orchesterversion'),
       ('Instrumentalversion'),
       ('Cover'),
       ('Live'),
       ('Langfassung'),
       ('Remastered'),
       ('Mashup');

ALTER TABLE tracks
    ADD COLUMN variant_id integer REFERENCES track_variants (id),
    ADD COLUMN parent_track_id integer REFERENCES tracks (entity_id) ON DELETE SET NULL,
    ADD CHECK (parent_track_id IS NULL OR variant_id IS NOT NULL),
    ADD CHECK (entity_id <> parent_track_id);

CREATE INDEX idx_tracks_parent_track_id ON tracks (parent_track_id);
