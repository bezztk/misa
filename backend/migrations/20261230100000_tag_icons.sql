ALTER TABLE tags
    ADD COLUMN icon_id INT,
    ADD CONSTRAINT tags_icon_id_fkey
        FOREIGN KEY (icon_id) REFERENCES media_assets (entity_id) ON DELETE RESTRICT;
CREATE INDEX idx_tags_icon_id ON tags (icon_id) WHERE icon_id IS NOT NULL;
