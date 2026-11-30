DROP TABLE literary_entries;
DROP TABLE book_annotations;
ALTER TABLE literary_categories RENAME TO text_categories;

CREATE TABLE text_entries
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    kind          text NOT NULL CHECK (kind IN ('highlight', 'quote', 'poem')),
    category_id   integer REFERENCES text_categories (id) ON DELETE SET NULL,
    title         text,
    content       text NOT NULL,
    author        text,
    book_id       uuid REFERENCES books (id) ON DELETE SET NULL,
    chapter_index integer CHECK (chapter_index >= 0),
    start_offset  integer CHECK (start_offset >= 0),
    end_offset    integer CHECK (end_offset > start_offset),
    created_at    timestamptz NOT NULL DEFAULT now(),
    updated_at    timestamptz NOT NULL DEFAULT now(),
    CHECK (author IS NULL OR (book_id IS NULL AND chapter_index IS NULL)),
    CHECK ((start_offset IS NULL AND end_offset IS NULL)
        OR (chapter_index IS NOT NULL AND start_offset IS NOT NULL AND end_offset IS NOT NULL)),
    UNIQUE (book_id, chapter_index, start_offset, end_offset)
);