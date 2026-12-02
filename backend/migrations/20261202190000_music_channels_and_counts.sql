CREATE TABLE music_channels
(
    id          integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    youtube_url text NOT NULL UNIQUE
);

ALTER TABLE tracks
    ADD COLUMN channel_id integer REFERENCES music_channels (id),
    ADD COLUMN view_count bigint CHECK (view_count >= 0),
    ADD COLUMN like_count bigint CHECK (like_count >= 0);