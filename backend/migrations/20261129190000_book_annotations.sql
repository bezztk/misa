CREATE TABLE book_annotations
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    book_id       uuid NOT NULL REFERENCES books (id) ON DELETE CASCADE,
    chapter_index integer NOT NULL CHECK (chapter_index >= 0),
    start_offset  integer NOT NULL CHECK (start_offset >= 0),
    end_offset    integer NOT NULL CHECK (end_offset > start_offset),
    selected_text text NOT NULL,
    created_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX book_annotations_location_idx
    ON book_annotations (book_id, chapter_index, start_offset, id);

ALTER TABLE literary_entries
    ADD COLUMN book_annotation_id integer UNIQUE REFERENCES book_annotations (id) ON DELETE SET NULL;
