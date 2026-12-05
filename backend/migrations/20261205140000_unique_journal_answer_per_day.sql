BEGIN;

DROP TABLE journal_entries;

CREATE TABLE journal_entries
(
    id         int GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    prompt_id  int REFERENCES journal_prompts (id),
    content    text NOT NULL,
    date       date NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (prompt_id, date)
);

CREATE INDEX journal_entries_date_idx ON journal_entries (date);

COMMIT;
