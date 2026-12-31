CREATE TABLE tag_group_relation_types
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO tag_group_relation_types (id, name)
VALUES (1, 'primary_classification');

CREATE TABLE tag_group_entity_type_relations
(
    id               INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    tag_group_id     INT REFERENCES tag_groups (id) ON DELETE CASCADE,
    entity_type_id   INT NOT NULL REFERENCES entity_types (id),
    relation_type_id INT NOT NULL REFERENCES tag_group_relation_types (id),
    UNIQUE (tag_group_id, entity_type_id, relation_type_id)
);
CREATE UNIQUE INDEX uq_tag_group_primary_classification
    ON tag_group_entity_type_relations (entity_type_id) WHERE relation_type_id = 1;

-- A relation without a tag group reserves the classification for the system.
INSERT INTO tag_group_entity_type_relations (entity_type_id, relation_type_id)
SELECT id, 1 FROM entity_types WHERE name = 'media_asset';
