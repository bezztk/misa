BEGIN;

ALTER TABLE persons
    ADD COLUMN birth_date_text text CHECK (birth_date IS NULL OR birth_date_text IS NULL),
    ADD COLUMN death_date_text text CHECK (death_date IS NULL OR death_date_text IS NULL),
    ADD COLUMN deathplace text;

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (66, 13, 17, 'birth_date_text'),
       (67, 13, 18, 'death_date_text'),
       (68, 13, 19, 'deathplace');

CREATE TABLE artworks
(
    media_asset_id     INT PRIMARY KEY REFERENCES media_assets (id) ON DELETE CASCADE,
    person_id          INT REFERENCES persons (entity_id) ON DELETE SET NULL,
    title              text NOT NULL CHECK (btrim(title) <> ''),
    description        text,
    creation_date_text text,
    location           text,
    collection         text,
    artwork_type       text,
    medium             text,
    source_url         text,
    image_rights       text
);
CREATE INDEX idx_artworks_person_id ON artworks (person_id) WHERE person_id IS NOT NULL;

COMMIT;
