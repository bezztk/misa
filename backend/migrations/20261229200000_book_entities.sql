BEGIN;

INSERT INTO entity_types (id, name) VALUES (32, 'book');

ALTER TABLE books ADD COLUMN entity_id INT;

WITH book_entities AS (
    SELECT id AS book_id, nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id
    FROM books
    ORDER BY id
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT entity_id, 32 FROM book_entities
    RETURNING id
)
UPDATE books
SET entity_id = mapping.entity_id
FROM book_entities AS mapping JOIN new_entities ON new_entities.id = mapping.entity_id
WHERE books.id = mapping.book_id;

ALTER TABLE text_entries
    DROP CONSTRAINT text_entries_book_id_fkey,
    DROP CONSTRAINT text_entries_book_id_chapter_index_start_offset_end_offset_key;

ALTER TABLE books
    DROP COLUMN id,
    ADD PRIMARY KEY (entity_id),
    ADD FOREIGN KEY (entity_id) REFERENCES entities (id) ON DELETE CASCADE;

ALTER TABLE text_entries
    ADD FOREIGN KEY (book_id) REFERENCES books (entity_id) ON DELETE SET NULL,
    ADD UNIQUE (book_id, chapter_index, start_offset, end_offset);

COMMIT;
