ALTER TABLE music_genres
    ADD COLUMN is_parent boolean NOT NULL DEFAULT FALSE;

INSERT INTO music_genres (name, is_parent)
VALUES ('Folk', FALSE),
       ('Soundtrack', FALSE),
       ('Jazz', FALSE),
       ('Latin', FALSE),
       ('Contemporary R&B', FALSE),
       ('Soul', FALSE),
       ('Funk', FALSE),
       ('Disco', FALSE),
       ('Classical', TRUE),
       ('Electronic', TRUE),
       ('Hip Hop', TRUE),
       ('Pop', TRUE),
       ('Rock', TRUE);
