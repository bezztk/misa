CREATE TABLE music_languages
(
    id           integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code         text NOT NULL UNIQUE,
    display_name text NOT NULL
);
INSERT INTO music_languages (code, display_name)
VALUES ('OTHER', 'Andere Sprache'),
       ('AR', 'Arabisch'),
       ('ZH', 'Chinesisch'),
       ('DE', 'Deutsch'),
       ('EN', 'Englisch'),
       ('FR', 'Französisch'),
       ('JA', 'Japanisch'),
       ('KO', 'Koreanisch'),
       ('MUL', 'Mehrsprachig'),
       ('FA', 'Persisch'),
       ('RU', 'Russisch'),
       ('ES', 'Spanisch'),
       ('TR', 'Türkisch');

ALTER TABLE tracks ADD COLUMN language_id integer REFERENCES music_languages (id);
