BEGIN;

INSERT INTO entity_types (id, name)
VALUES (16, 'food_item'),
       (17, 'product');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (54, 16, 1, 'reference_unit'),
       (55, 16, 2, 'energy_kcal'),
       (56, 16, 3, 'fat'),
       (57, 16, 4, 'saturated_fat'),
       (58, 16, 5, 'carbohydrates'),
       (59, 16, 6, 'sugars'),
       (60, 16, 7, 'protein'),
       (61, 16, 8, 'salt'),
       (62, 16, 9, 'fiber'),
       (63, 17, 1, 'price'),
       (64, 17, 2, 'rating'),
       (65, 17, 3, 'rating_reason');

CREATE TABLE product_categories
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

CREATE TABLE products
(
    id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    category_id   INT REFERENCES product_categories (id) ON DELETE SET NULL,
    name          text NOT NULL,
    brand         text,
    gtin          text UNIQUE,
    image_id      INT REFERENCES media_assets (id) ON DELETE SET NULL,
    price         numeric,
    rating        INT CHECK (rating BETWEEN 1 AND 5),
    rating_reason text
);
CREATE INDEX idx_products_category_id ON products (category_id) WHERE category_id IS NOT NULL;
CREATE INDEX idx_products_image_id ON products (image_id) WHERE image_id IS NOT NULL;

CREATE TABLE food_items
(
    id             INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    product_id     INT NOT NULL UNIQUE REFERENCES products (id),
    reference_unit text NOT NULL CHECK (reference_unit IN ('100g', '100ml')),
    energy_kcal    numeric NOT NULL,
    fat            numeric NOT NULL,
    saturated_fat  numeric NOT NULL,
    carbohydrates numeric NOT NULL,
    sugars         numeric NOT NULL,
    protein        numeric NOT NULL,
    salt           numeric NOT NULL,
    fiber          numeric
);

COMMIT;
