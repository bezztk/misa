CREATE UNIQUE INDEX uq_tag_group_rating_classification
    ON tag_group_entity_type_relations (entity_type_id) WHERE relation_type_id = 2;
