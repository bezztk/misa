BEGIN;

CREATE TABLE genre_classification_ratings
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO genre_classification_ratings (id, name)
VALUES (0, 'Nicht klassifiziert'),
       (1, 'Unsicher'),
       (2, 'Teilweise sicher'),
       (3, 'Sicher');

ALTER TABLE tracks
    ADD COLUMN genre_classification_rating_id INT NOT NULL DEFAULT 0 REFERENCES genre_classification_ratings (id);

UPDATE tracks
SET genre_classification_rating_id = 1
WHERE EXISTS (SELECT 1 FROM track_genre_assignments WHERE track_id = tracks.entity_id);

COMMIT;
