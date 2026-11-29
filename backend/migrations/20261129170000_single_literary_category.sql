ALTER TABLE literary_entries
    ADD COLUMN category_id integer REFERENCES literary_categories (id) ON DELETE SET NULL;

UPDATE literary_entries
SET category_id = (
    SELECT category_id
    FROM literary_entry_categories
    WHERE entry_id = literary_entries.id
);

DROP TABLE literary_entry_categories;
