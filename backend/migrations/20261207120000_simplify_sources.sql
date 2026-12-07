CREATE TABLE source_categories
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

ALTER TABLE sources
    ADD COLUMN category_id INT REFERENCES source_categories (id) ON DELETE SET NULL,
    DROP COLUMN resource_type_id,
    DROP COLUMN description,
    DROP COLUMN thumbnail_url,
    DROP COLUMN metadata,
    DROP COLUMN updated_at,
    DROP COLUMN favicon_mime_type;

DROP TABLE resource_types;
