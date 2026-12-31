ALTER TABLE artworks DROP COLUMN person_id;

DROP TABLE person_social_accounts, persons;

DELETE FROM entities WHERE type_id = 13;
DELETE FROM entity_fields WHERE entity_type_id = 13;
DELETE FROM tag_group_entity_type_relations WHERE entity_type_id = 13;
DELETE FROM entity_types WHERE id = 13;
