BEGIN;

ALTER TABLE media_assets ADD COLUMN media_type text NOT NULL DEFAULT 'image';

ALTER TABLE media_assets
    ALTER COLUMN media_type DROP DEFAULT,
    ADD CONSTRAINT media_assets_media_type_check CHECK (media_type IN ('image', 'video', 'icon')),
    ADD COLUMN data bytea,
    ADD CONSTRAINT media_assets_icon_fields_check CHECK (
        (media_type = 'icon') = (data IS NOT NULL) AND
        (media_type <> 'icon' OR
         (album_id IS NULL AND mime_type = 'image/png' AND duration_ms IS NULL AND NOT is_favorite))
    );
CREATE INDEX idx_media_assets_icons ON media_assets (id DESC) WHERE media_type = 'icon';

ALTER TABLE contexts
    DROP COLUMN icon,
    ADD COLUMN icon_id INT,
    ADD CONSTRAINT contexts_icon_id_fkey
        FOREIGN KEY (icon_id) REFERENCES media_assets (id) ON DELETE RESTRICT;
CREATE INDEX idx_contexts_icon_id ON contexts (icon_id) WHERE icon_id IS NOT NULL;

COMMIT;
