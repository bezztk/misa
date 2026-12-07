CREATE TABLE media_albums
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name varchar(200) NOT NULL
);

CREATE TABLE media_assets
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    album_id    INT REFERENCES media_albums (id) ON DELETE SET NULL,
    filename    text NOT NULL,
    mime_type   text NOT NULL,
    size_bytes  bigint NOT NULL CHECK (size_bytes > 0),
    width       INT NOT NULL CHECK (width > 0),
    height      INT NOT NULL CHECK (height > 0),
    duration_ms bigint CHECK (duration_ms > 0),
    captured_at timestamp,
    added_at    timestamptz NOT NULL DEFAULT NOW(),
    is_favorite boolean NOT NULL DEFAULT FALSE
);
CREATE INDEX idx_media_assets_album_id ON media_assets (album_id, id DESC);
CREATE INDEX idx_media_assets_favorites ON media_assets (id DESC) WHERE is_favorite;
