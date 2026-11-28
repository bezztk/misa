ALTER TABLE sources
    ALTER COLUMN url DROP NOT NULL,
    ADD COLUMN file_path text,
    ADD CONSTRAINT sources_location_check CHECK ((url IS NULL) <> (file_path IS NULL));
