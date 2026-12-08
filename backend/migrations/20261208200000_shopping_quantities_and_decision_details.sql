BEGIN;

ALTER TABLE shopping_list_items
    ADD COLUMN quantity INT,
    ADD COLUMN quantity_unit text,
    ADD CONSTRAINT shopping_list_items_quantity_check CHECK (
        (quantity IS NULL AND quantity_unit IS NULL)
        OR (quantity IS NOT NULL AND quantity > 0 AND quantity_unit IS NOT NULL
            AND quantity_unit IN ('piece', 'g', 'ml'))
    );

CREATE UNIQUE INDEX idx_shopping_list_items_active_product ON shopping_list_items (product_id) WHERE status = 0;

ALTER TABLE purchase_decisions
    ADD COLUMN budget numeric(12, 2),
    ADD CONSTRAINT purchase_decisions_budget_check CHECK (budget >= 0);

ALTER TABLE purchase_decision_products ADD COLUMN note text;

COMMIT;
