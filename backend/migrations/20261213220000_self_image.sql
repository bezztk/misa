BEGIN;

INSERT INTO entity_types (id, name)
VALUES (24, 'principle'), (25, 'personal_rule'), (26, 'personal_boundary');

ALTER TABLE entities ADD COLUMN archived_at timestamptz;

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (76, 24, 1, 'name'),
       (77, 24, 2, 'description'),
       (78, 25, 1, 'statement'),
       (79, 25, 2, 'principle_id'),
       (80, 26, 1, 'statement'),
       (81, 26, 2, 'principle_id'),
       (82, 26, 3, 'initial_response'),
       (83, 26, 4, 'repeated_response');

CREATE TABLE principles
(
    entity_id   INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name        text NOT NULL CHECK (btrim(name) <> ''),
    description text
);

CREATE TABLE personal_rules
(
    entity_id    INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    principle_id INT REFERENCES principles (entity_id) ON DELETE SET NULL,
    statement    text NOT NULL CHECK (btrim(statement) <> '')
);
CREATE INDEX idx_personal_rules_principle ON personal_rules (principle_id);

CREATE TABLE personal_boundaries
(
    entity_id         INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    principle_id      INT REFERENCES principles (entity_id) ON DELETE SET NULL,
    statement         text NOT NULL CHECK (btrim(statement) <> ''),
    initial_response  text,
    repeated_response text
);
CREATE INDEX idx_personal_boundaries_principle ON personal_boundaries (principle_id);

COMMIT;
