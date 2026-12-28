BEGIN;

DROP TABLE decisions, decision_alternatives, decision_forecasts, experiments,
    principles, personal_rules, personal_boundaries, self_image_entries,
    character_traits, character_trait_statuses;

DELETE FROM entities WHERE type_id IN (21, 22, 23, 24, 25, 26, 27, 28);
DELETE FROM entity_fields WHERE entity_type_id IN (24, 25, 26, 27, 28);
DELETE FROM entity_types WHERE id IN (21, 22, 23, 24, 25, 26, 27, 28);

ALTER TABLE entities DROP COLUMN archived_at;

COMMIT;
