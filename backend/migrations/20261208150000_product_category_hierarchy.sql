BEGIN;

ALTER TABLE product_categories
    ADD COLUMN parent_id INT REFERENCES product_categories (id) ON DELETE RESTRICT,
    ADD CONSTRAINT product_categories_parent_not_self CHECK (parent_id <> id);

CREATE INDEX idx_product_categories_parent_id ON product_categories (parent_id) WHERE parent_id IS NOT NULL;

ALTER TABLE products
    DROP CONSTRAINT products_category_id_fkey,
    ADD CONSTRAINT products_category_id_fkey
        FOREIGN KEY (category_id) REFERENCES product_categories (id) ON DELETE RESTRICT;

COMMIT;
