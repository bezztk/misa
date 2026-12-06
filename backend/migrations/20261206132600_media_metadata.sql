ALTER TABLE media
    ADD COLUMN original_language text,
    ADD COLUMN production_countries text[] NOT NULL DEFAULT '{}',
    ADD COLUMN production_companies text[] NOT NULL DEFAULT '{}',
    ADD COLUMN networks text[] NOT NULL DEFAULT '{}';
