CREATE TABLE system_routine_types
(
    key  text PRIMARY KEY,
    name varchar(150) NOT NULL
);

INSERT INTO system_routine_types (key, name)
VALUES ('rss', 'RSS-Feeds lesen');

ALTER TABLE routines
    ADD COLUMN system_routine_type_key text UNIQUE REFERENCES system_routine_types (key);
