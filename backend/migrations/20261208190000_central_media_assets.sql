BEGIN;

UPDATE contexts SET icon_id = NULL, icon_color = NULL WHERE icon_id IS NOT NULL;
UPDATE knowledge_domains SET icon_id = NULL, icon_color = NULL WHERE icon_id IS NOT NULL;
UPDATE journal_prompts SET icon_id = NULL, icon_color = NULL WHERE icon_id IS NOT NULL;
DELETE FROM media_assets;

ALTER TABLE media_assets
    DROP CONSTRAINT media_assets_inline_image_check,
    DROP COLUMN data,
    ADD COLUMN thumbnail bytea;

ALTER TABLE products
    DROP COLUMN image,
    ADD COLUMN image_id INT REFERENCES media_assets (id) ON DELETE SET NULL;
CREATE INDEX idx_products_image_id ON products (image_id) WHERE image_id IS NOT NULL;

INSERT INTO media_albums (name, is_system, system_key)
VALUES ('Produktbilder', TRUE, 'products');

COMMIT;
