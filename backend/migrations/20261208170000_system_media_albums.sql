BEGIN;

ALTER TABLE media_albums
    ADD COLUMN is_system boolean NOT NULL DEFAULT FALSE,
    ADD COLUMN system_key text UNIQUE,
    ADD CONSTRAINT media_albums_system_key_check CHECK (is_system = (system_key IS NOT NULL));

INSERT INTO media_albums (name, is_system, system_key)
VALUES ('Icons', TRUE, 'icons'), ('Produktbilder', TRUE, 'products');

DELETE FROM media_assets where media_type = 'icon';

DROP INDEX idx_media_assets_icons;
ALTER TABLE media_assets
    DROP CONSTRAINT media_assets_media_type_check,
    DROP CONSTRAINT media_assets_icon_fields_check,
    ADD CONSTRAINT media_assets_media_type_check CHECK (media_type IN ('image', 'video')),
    ADD CONSTRAINT media_assets_inline_image_check CHECK (
        data IS NULL OR (media_type = 'image' AND album_id IS NOT NULL AND
                        mime_type = 'image/png' AND duration_ms IS NULL AND NOT is_favorite)
    );

COMMIT;
