DELETE FROM entities WHERE type_id = 8;
DELETE FROM entity_fields WHERE entity_type_id = 8;
DELETE FROM entity_types WHERE id = 8;
DROP TABLE attachments;

CREATE TABLE domain_node_sources
(
    domain_node_id integer NOT NULL REFERENCES domain_nodes (entity_id) ON DELETE CASCADE,
    source_id      uuid    NOT NULL REFERENCES sources (id) ON DELETE CASCADE,
    PRIMARY KEY (domain_node_id, source_id)
);
