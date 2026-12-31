INSERT INTO tag_group_relation_types (id, name)
VALUES (2, 'rating');

WITH rating_group AS (
    INSERT INTO tag_groups (name, allow_multiple)
    VALUES ('Bewertung', false)
    RETURNING id
), rating_types AS (
    INSERT INTO tag_group_entity_type_relations (tag_group_id, entity_type_id, relation_type_id)
    SELECT rating_group.id, entity_types.id, 2
    FROM rating_group CROSS JOIN entity_types
    WHERE entity_types.name IN ('book', 'media', 'track')
)
INSERT INTO tags (name, color, sort_order, tag_group_id)
SELECT rating.name, rating.color, rating.sort_order, rating_group.id
FROM rating_group
CROSS JOIN (VALUES
    ('Enttäuschend', '#E8A0A0', 1),
    ('Durchschnittlich', '#B9BAC0', 2),
    ('Empfehlenswert', '#A4C6EE', 3),
    ('Herausragend', '#DBBBFF', 4)
) AS rating(name, color, sort_order);
