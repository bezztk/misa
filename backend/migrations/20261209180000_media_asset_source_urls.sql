ALTER TABLE media_assets ADD COLUMN source_url text;

UPDATE media_assets
SET source_url = artworks.source_url
FROM artworks
WHERE media_assets.id = artworks.media_asset_id
  AND artworks.source_url IS NOT NULL;

ALTER TABLE artworks DROP COLUMN source_url;
