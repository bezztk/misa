BEGIN;

ALTER TABLE journal_entries
    ADD COLUMN content_en text,
    ADD COLUMN content_tr text;

CREATE TABLE languages
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL,
    code text NOT NULL UNIQUE
);

INSERT INTO languages (name, code)
VALUES ('Deutsch', 'de'),
       ('Englisch', 'en'),
       ('Türkisch', 'tr');

CREATE TABLE meanings
(
    id    INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title text NOT NULL
);

CREATE TABLE words
(
    id               INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    meaning_id       INT NOT NULL REFERENCES meanings (id) ON DELETE CASCADE,
    language_id      INT NOT NULL REFERENCES languages (id),
    term             text NOT NULL,
    example_sentence text,
    explanation      text
);
CREATE INDEX idx_words_meaning_id ON words (meaning_id);

COMMIT;
