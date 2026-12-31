-- Die Musikstufen 1 bis 3 entsprechen den Tag-Stufen 2 bis 4.
INSERT INTO entity_tags (entity_id, tag_id)
SELECT legacy.entity_id, tag.id
FROM (
    SELECT entity_id, personal_rating AS rating_level FROM media WHERE personal_rating IS NOT NULL
    UNION ALL
    SELECT entity_id, rating_id + 1 FROM tracks WHERE rating_id IS NOT NULL
) legacy
JOIN entities entity ON entity.id = legacy.entity_id
JOIN tag_group_entity_type_relations scope ON scope.entity_type_id = entity.type_id AND scope.relation_type_id = 2
JOIN tags tag ON tag.tag_group_id = scope.tag_group_id
             AND tag.sort_order = legacy.rating_level
             AND tag.parent_id IS NULL;
