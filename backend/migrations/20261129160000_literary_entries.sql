CREATE TABLE literary_entries
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    kind       text NOT NULL CHECK (kind IN ('quote', 'poem')),
    content    text NOT NULL,
    title      text CHECK (title IS NULL OR kind = 'poem'),
    source     text,
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE literary_categories
(
    id   integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

CREATE TABLE literary_entry_categories
(
    entry_id    integer NOT NULL REFERENCES literary_entries (id) ON DELETE CASCADE,
    category_id integer NOT NULL REFERENCES literary_categories (id) ON DELETE CASCADE,
    PRIMARY KEY (entry_id, category_id)
);
