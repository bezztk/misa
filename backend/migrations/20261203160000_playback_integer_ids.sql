DROP TABLE playback_segments;
DROP TABLE playback_sessions;

CREATE TABLE playback_sessions
(
    id           integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    track_id     integer NOT NULL REFERENCES tracks (entity_id) ON DELETE CASCADE,
    started_at   timestamptz NOT NULL,
    ended_at     timestamptz,
    is_completed boolean NOT NULL DEFAULT false,

    CHECK (NOT is_completed OR ended_at IS NOT NULL),
    CHECK (ended_at >= started_at)
);
CREATE INDEX idx_playback_sessions_track_id ON playback_sessions (track_id);

CREATE TABLE playback_segments
(
    id                integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    session_id        integer NOT NULL REFERENCES playback_sessions (id) ON DELETE CASCADE,
    started_at        timestamptz NOT NULL,
    ended_at          timestamptz,
    last_synced_at    timestamptz NOT NULL,
    start_position_ms bigint NOT NULL CHECK (start_position_ms >= 0),
    end_position_ms   bigint NOT NULL CHECK (end_position_ms >= start_position_ms),

    CHECK (last_synced_at >= started_at),
    CHECK (ended_at = last_synced_at)
);
CREATE INDEX idx_playback_segments_session_id ON playback_segments (session_id);
CREATE UNIQUE INDEX unique_open_playback_segment
    ON playback_segments (session_id) WHERE ended_at IS NULL;
