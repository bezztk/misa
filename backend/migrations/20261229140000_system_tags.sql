ALTER TABLE tags
    ADD COLUMN system_key text UNIQUE;

INSERT INTO tags (name, system_key)
VALUES ('Favorit', 'favorite');
