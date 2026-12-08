BEGIN;

DELETE FROM media_assets
WHERE album_id = (SELECT id FROM media_albums WHERE system_key = 'products');

DELETE FROM media_albums WHERE system_key = 'products';

DROP INDEX idx_products_image_id;
ALTER TABLE products
    DROP COLUMN image_id,
    ADD COLUMN image BYTEA;

COMMIT;
