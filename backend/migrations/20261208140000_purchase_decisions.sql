BEGIN;

CREATE TABLE purchase_decisions
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name        text NOT NULL,
    description text,
    status      INT NOT NULL DEFAULT 0 CHECK (status IN (0, 1, 2))
);

CREATE TABLE purchase_decision_products
(
    purchase_decision_id INT NOT NULL REFERENCES purchase_decisions (id) ON DELETE CASCADE,
    product_id           INT NOT NULL REFERENCES products (id) ON DELETE CASCADE,
    PRIMARY KEY (purchase_decision_id, product_id)
);
CREATE INDEX idx_purchase_decision_products_product_id ON purchase_decision_products (product_id);

COMMIT;
