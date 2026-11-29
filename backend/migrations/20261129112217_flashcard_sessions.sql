-- Add migration script here
CREATE TABLE flashcard_sessions
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    started_at timestamptz NOT NULL DEFAULT now(),
    ended_at   timestamptz
);

ALTER TABLE flashcard_reviews
    ADD COLUMN session_id integer REFERENCES flashcard_sessions (id) ON DELETE SET NULL;

CREATE INDEX idx_flashcard_reviews_session_time
    ON flashcard_reviews (session_id, reviewed_at DESC);
