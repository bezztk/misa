BEGIN;

DROP TABLE words;
DROP TABLE languages;
DROP TABLE meanings;

CREATE TABLE expression_types
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO expression_types (id, name)
VALUES (1, 'Wort'),
       (2, 'Redewendung'),
       (3, 'Formulierung');

CREATE TABLE parts_of_speech
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO parts_of_speech (id, name)
VALUES (1, 'Substantiv'),
       (2, 'Verb'),
       (3, 'Adjektiv'),
       (4, 'Adverb'),
       (5, 'Pronomen'),
       (6, 'Präposition'),
       (7, 'Konjunktion'),
       (8, 'Artikel'),
       (9, 'Numerale'),
       (10, 'Interjektion'),
       (11, 'Partikel');

CREATE TABLE usage_goals
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO usage_goals (id, name)
VALUES (1, 'Neutral'),
       (2, 'Häufiger verwenden'),
       (3, 'Seltener verwenden'),
       (4, 'Vermeiden');

CREATE TABLE meanings
(
    id    INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title text NOT NULL
);

CREATE TABLE expressions
(
    id                       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    meaning_id               INT REFERENCES meanings (id) ON DELETE SET NULL,
    expression_type_id       INT NOT NULL REFERENCES expression_types (id),
    part_of_speech_id        INT REFERENCES parts_of_speech (id),
    explanation              text,
    de_content               text,
    de_example_sentence      text,
    de_no_direct_translation boolean NOT NULL DEFAULT false,
    de_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    de_is_favorite           boolean NOT NULL DEFAULT false,
    en_content               text,
    en_example_sentence      text,
    en_no_direct_translation boolean NOT NULL DEFAULT false,
    en_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    en_is_favorite           boolean NOT NULL DEFAULT false,
    tr_content               text,
    tr_example_sentence      text,
    tr_no_direct_translation boolean NOT NULL DEFAULT false,
    tr_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    tr_is_favorite           boolean NOT NULL DEFAULT false,
    CHECK ((expression_type_id = 1) = (part_of_speech_id IS NOT NULL)),
    CHECK (COALESCE(de_content, en_content, tr_content) IS NOT NULL),
    CHECK (de_content IS NULL OR (btrim(de_content) <> '' AND NOT de_no_direct_translation)),
    CHECK (en_content IS NULL OR (btrim(en_content) <> '' AND NOT en_no_direct_translation)),
    CHECK (tr_content IS NULL OR (btrim(tr_content) <> '' AND NOT tr_no_direct_translation))
);
CREATE INDEX idx_expressions_meaning_id ON expressions (meaning_id);

COMMIT;
