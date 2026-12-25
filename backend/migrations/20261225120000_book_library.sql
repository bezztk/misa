ALTER TABLE books
    ADD COLUMN description text,
    ADD COLUMN language text,
    ADD COLUMN publication_year integer CHECK (publication_year BETWEEN 1 AND 9999),
    ADD COLUMN word_count integer CHECK (word_count >= 0),
    ADD COLUMN progress_words integer NOT NULL DEFAULT 0 CHECK (progress_words >= 0 AND progress_words <= word_count),
    ADD COLUMN is_read boolean NOT NULL DEFAULT false,
    ADD COLUMN added_at timestamptz NOT NULL DEFAULT now(),
    ADD COLUMN last_read_at timestamptz;
