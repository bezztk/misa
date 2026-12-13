BEGIN;

INSERT INTO entity_types (id, name)
VALUES (27, 'self_image_entry'), (28, 'character_trait');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (84, 27, 1, 'content'),
       (85, 27, 2, 'type'),
       (86, 28, 1, 'name'),
       (87, 28, 2, 'description'),
       (88, 28, 3, 'status');

CREATE TABLE self_image_entries
(
    entity_id INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    type      text NOT NULL CHECK (type IN ('strength', 'weakness', 'life_goal')),
    content   text NOT NULL CHECK (content ~ '[^[:space:]]')
);

CREATE TABLE character_trait_statuses
(
    id           INT PRIMARY KEY,
    name         text NOT NULL UNIQUE,
    display_name text NOT NULL
);
INSERT INTO character_trait_statuses (id, name, display_name)
VALUES (1, 'lost', 'Verloren'),
       (2, 'discarded', 'Bewusst abgelegt'),
       (3, 'diminishing', 'Im Abbau'),
       (4, 'established', 'Ausgeprägt'),
       (5, 'developing', 'In Entwicklung'),
       (6, 'aspired', 'Angestrebt');

CREATE TABLE character_traits
(
    entity_id   INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name        text NOT NULL CHECK (name ~ '[^[:space:]]'),
    description text,
    status      text NOT NULL REFERENCES character_trait_statuses (name)
);

COMMIT;
