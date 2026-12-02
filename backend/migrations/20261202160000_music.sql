INSERT INTO entity_types (id, name) VALUES (14, 'track');

CREATE TABLE music_ratings
(
    id   integer PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO music_ratings (id, name)
VALUES (1, 'Durchschnittlich'),
       (2, 'Hörenswert'),
       (3, 'Herausragend');

CREATE TABLE music_genres
(
    id        integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name      text NOT NULL,
    parent_id integer REFERENCES music_genres (id),

    CHECK (id <> parent_id)
);
CREATE INDEX idx_music_genres_parent_id ON music_genres (parent_id);

CREATE TABLE tracks
(
    entity_id    integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title        text NOT NULL,
    rating_id    integer REFERENCES music_ratings (id),
    youtube_id   text NOT NULL UNIQUE,
    file_path    text NOT NULL,
    duration     integer NOT NULL CHECK (duration > 0), -- Whole seconds.
    needs_review boolean NOT NULL
);

CREATE TABLE track_genre_assignments
(
    track_id integer NOT NULL REFERENCES tracks (entity_id) ON DELETE CASCADE,
    genre_id integer NOT NULL REFERENCES music_genres (id),

    PRIMARY KEY (track_id, genre_id)
);
CREATE INDEX idx_track_genre_assignments_genre_id ON track_genre_assignments (genre_id);
