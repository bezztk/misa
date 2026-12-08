BEGIN;

CREATE TABLE product_sources
(
    id         INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    product_id INT NOT NULL REFERENCES products (id) ON DELETE CASCADE,
    name       text,
    url        text,
    price      numeric,
    CHECK (NULLIF(btrim(name), '') IS NOT NULL OR NULLIF(btrim(url), '') IS NOT NULL)
);
CREATE INDEX idx_product_sources_product_id ON product_sources (product_id);

ALTER TABLE products DROP COLUMN gtin, DROP COLUMN price;

DELETE FROM entities WHERE type_id = 16;
DROP TABLE food_items;
DELETE FROM entity_fields WHERE entity_type_id = 16;
DELETE FROM entity_types WHERE id = 16;

-- Existing product price versions still need their field definition.
DELETE FROM entity_field_versions WHERE field_id = 63;
DELETE FROM entity_fields WHERE id = 63;

COMMIT;
