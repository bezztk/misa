BEGIN;

CREATE TABLE shopping_list_items
(
    id         INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    product_id INT NOT NULL REFERENCES products (id) ON DELETE RESTRICT,
    status     INT NOT NULL DEFAULT 0 CHECK (status IN (0, 1, 2))
);
CREATE INDEX idx_shopping_list_items_product_id ON shopping_list_items (product_id);
CREATE INDEX idx_shopping_list_items_active ON shopping_list_items (id DESC) WHERE status = 0;

COMMIT;
