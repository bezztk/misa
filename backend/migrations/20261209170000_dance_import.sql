BEGIN;

CREATE TABLE dance_cameras
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code text NOT NULL UNIQUE,
    name text NOT NULL
);

INSERT INTO dance_cameras (code, name)
VALUES ('c01', 'Kamera 01'),
       ('c02', 'Kamera 02');

CREATE TABLE dance_recordings
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    dance_id    INT NOT NULL REFERENCES dances (id) ON DELETE CASCADE,
    dancer_code text NOT NULL,
    music_code  text NOT NULL,
    bpm         INT NOT NULL CHECK (bpm > 0),
    UNIQUE (dance_id, dancer_code, music_code)
);

CREATE TABLE dance_videos
(
    recording_id   INT NOT NULL REFERENCES dance_recordings (id) ON DELETE CASCADE,
    camera_id      INT NOT NULL REFERENCES dance_cameras (id),
    media_asset_id INT NOT NULL UNIQUE REFERENCES media_assets (id) ON DELETE CASCADE,
    PRIMARY KEY (recording_id, camera_id)
);

COMMIT;
