BEGIN;

ALTER TABLE shopping_list_items
    ALTER COLUMN product_id DROP NOT NULL,
    ADD COLUMN bls_food_id INT,
    ADD CONSTRAINT shopping_list_items_bls_food_id_fkey
        FOREIGN KEY (bls_food_id) REFERENCES bls_foods (id) ON DELETE RESTRICT,
    ADD CONSTRAINT shopping_list_items_reference_check CHECK (num_nonnulls(product_id, bls_food_id) = 1);

CREATE UNIQUE INDEX idx_shopping_list_items_active_bls_food ON shopping_list_items (bls_food_id) WHERE status = 0;

COMMIT;
