BEGIN;

ALTER TABLE artworks DROP CONSTRAINT artworks_media_asset_id_fkey, DROP CONSTRAINT artworks_pkey;
ALTER TABLE contexts DROP CONSTRAINT contexts_icon_id_fkey;
ALTER TABLE knowledge_domains DROP CONSTRAINT knowledge_domains_icon_id_fkey;
ALTER TABLE products DROP CONSTRAINT products_image_id_fkey;
ALTER TABLE recipes DROP CONSTRAINT recipes_media_asset_id_fkey;
ALTER TABLE dance_videos
    DROP CONSTRAINT dance_videos_media_asset_id_fkey,
    DROP CONSTRAINT dance_videos_media_asset_id_key;
ALTER TABLE fitness_exercises
    DROP CONSTRAINT fitness_exercises_image_media_asset_id_fkey,
    DROP CONSTRAINT fitness_exercises_gif_media_asset_id_fkey;
ALTER TABLE fitness_body_media
    DROP CONSTRAINT fitness_body_media_media_asset_id_fkey,
    DROP CONSTRAINT fitness_body_media_pkey;
ALTER TABLE journal_prompts DROP CONSTRAINT journal_prompts_icon_id_fkey;

UPDATE artworks SET media_asset_id = asset.entity_id
FROM media_assets asset WHERE artworks.media_asset_id = asset.id;
UPDATE contexts SET icon_id = asset.entity_id
FROM media_assets asset WHERE contexts.icon_id = asset.id;
UPDATE knowledge_domains SET icon_id = asset.entity_id
FROM media_assets asset WHERE knowledge_domains.icon_id = asset.id;
UPDATE products SET image_id = asset.entity_id
FROM media_assets asset WHERE products.image_id = asset.id;
UPDATE recipes SET media_asset_id = asset.entity_id
FROM media_assets asset WHERE recipes.media_asset_id = asset.id;
UPDATE dance_videos SET media_asset_id = asset.entity_id
FROM media_assets asset WHERE dance_videos.media_asset_id = asset.id;
UPDATE fitness_exercises SET image_media_asset_id = image.entity_id, gif_media_asset_id = gif.entity_id
FROM media_assets image, media_assets gif
WHERE fitness_exercises.image_media_asset_id = image.id AND fitness_exercises.gif_media_asset_id = gif.id;
UPDATE fitness_body_media SET media_asset_id = asset.entity_id
FROM media_assets asset WHERE fitness_body_media.media_asset_id = asset.id;
UPDATE journal_prompts SET icon_id = asset.entity_id
FROM media_assets asset WHERE journal_prompts.icon_id = asset.id;

-- Keep the existing identity sequence and filenames on disk.
ALTER TABLE media_assets RENAME COLUMN id TO storage_key;
ALTER TABLE media_assets
    DROP CONSTRAINT media_assets_pkey,
    DROP CONSTRAINT media_assets_entity_id_key,
    ADD PRIMARY KEY (entity_id),
    ADD UNIQUE (storage_key);
DROP INDEX idx_media_assets_album_id;
CREATE INDEX idx_media_assets_album_id ON media_assets (album_id, entity_id DESC);

ALTER TABLE artworks
    ADD PRIMARY KEY (media_asset_id),
    ADD FOREIGN KEY (media_asset_id) REFERENCES media_assets (entity_id) ON DELETE CASCADE;
ALTER TABLE contexts ADD FOREIGN KEY (icon_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT;
ALTER TABLE knowledge_domains ADD FOREIGN KEY (icon_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT;
ALTER TABLE products ADD FOREIGN KEY (image_id) REFERENCES media_assets (entity_id) ON DELETE SET NULL;
ALTER TABLE recipes ADD FOREIGN KEY (media_asset_id) REFERENCES media_assets (entity_id) ON DELETE SET NULL;
ALTER TABLE dance_videos
    ADD UNIQUE (media_asset_id),
    ADD FOREIGN KEY (media_asset_id) REFERENCES media_assets (entity_id) ON DELETE CASCADE;
ALTER TABLE fitness_exercises
    ADD FOREIGN KEY (image_media_asset_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT,
    ADD FOREIGN KEY (gif_media_asset_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT;
ALTER TABLE fitness_body_media
    ADD PRIMARY KEY (media_asset_id),
    ADD FOREIGN KEY (media_asset_id) REFERENCES media_assets (entity_id) ON DELETE CASCADE;
ALTER TABLE journal_prompts ADD FOREIGN KEY (icon_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT;

COMMIT;
