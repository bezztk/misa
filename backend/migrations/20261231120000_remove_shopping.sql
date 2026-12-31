DROP TABLE shopping_list_items, purchase_decision_products, purchase_decisions,
           product_sources, products, product_categories;

DELETE FROM entities WHERE type_id = 17;
DELETE FROM entity_fields WHERE entity_type_id = 17;
DELETE FROM tag_group_entity_type_relations WHERE entity_type_id = 17;
DELETE FROM entity_types WHERE id = 17;

DELETE FROM media_albums WHERE system_key = 'products';
