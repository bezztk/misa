INSERT INTO tag_entity_types (tag_id, entity_type_id)
SELECT tags.id, entity_types.id
FROM tags CROSS JOIN entity_types
WHERE tags.system_key = 'favorite' AND entity_types.name = 'track';
