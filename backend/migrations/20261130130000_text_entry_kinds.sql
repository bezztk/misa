CREATE TABLE text_entry_kinds
(
    name         text PRIMARY KEY,
    display_name text NOT NULL
);

INSERT INTO text_entry_kinds (name, display_name)
VALUES ('highlight', 'Markierung'),
       ('quote', 'Zitat'),
       ('poem', 'Gedicht');

ALTER TABLE text_entries
    DROP CONSTRAINT text_entries_kind_check,
    ADD FOREIGN KEY (kind) REFERENCES text_entry_kinds (name);
