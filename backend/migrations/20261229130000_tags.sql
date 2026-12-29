CREATE TABLE tag_groups
(
    id             INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name           text    NOT NULL,
    sort_order     INT     NOT NULL DEFAULT 0,
    allow_multiple boolean NOT NULL DEFAULT true
);

CREATE TABLE tags
(
    id           INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name         text NOT NULL,
    color        varchar(7),
    sort_order   INT  NOT NULL DEFAULT 0,
    tag_group_id INT REFERENCES tag_groups (id) ON DELETE RESTRICT,
    parent_id    INT REFERENCES tags (id) ON DELETE SET NULL
);
CREATE INDEX idx_tags_tag_group_id ON tags (tag_group_id);
CREATE INDEX idx_tags_parent_id ON tags (parent_id);

-- Empty type scopes are global. A grouped tag is available where both scopes apply.
CREATE TABLE tag_entity_types
(
    tag_id         INT NOT NULL REFERENCES tags (id) ON DELETE CASCADE,
    entity_type_id INT NOT NULL REFERENCES entity_types (id) ON DELETE RESTRICT,
    PRIMARY KEY (tag_id, entity_type_id)
);

CREATE TABLE tag_group_entity_types
(
    tag_group_id   INT NOT NULL REFERENCES tag_groups (id) ON DELETE CASCADE,
    entity_type_id INT NOT NULL REFERENCES entity_types (id) ON DELETE RESTRICT,
    PRIMARY KEY (tag_group_id, entity_type_id)
);

CREATE TABLE entity_tags
(
    entity_id INT NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    tag_id    INT NOT NULL REFERENCES tags (id) ON DELETE CASCADE,
    PRIMARY KEY (entity_id, tag_id)
);
CREATE INDEX idx_entity_tags_tag_id ON entity_tags (tag_id);
