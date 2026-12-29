BEGIN;

INSERT INTO entity_types (id, name) VALUES (29, 'media_asset');

INSERT INTO tag_entity_types (tag_id, entity_type_id)
SELECT id, 29 FROM tags WHERE system_key = 'favorite';

ALTER TABLE media_assets ADD COLUMN entity_id INT;

WITH asset_entities AS (
    SELECT id AS asset_id, nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id
    FROM media_assets
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 29 FROM asset_entities
    RETURNING id
)
UPDATE media_assets asset
SET entity_id = mapping.entity_id
FROM asset_entities mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE asset.id = mapping.asset_id;

DROP INDEX idx_media_assets_favorites;
ALTER TABLE media_assets
    ALTER COLUMN entity_id SET NOT NULL,
    ADD UNIQUE (entity_id),
    ADD FOREIGN KEY (entity_id) REFERENCES entities (id) ON DELETE CASCADE,
    DROP COLUMN is_favorite;

COMMIT;
