BEGIN;

CREATE TABLE bls_foods
(
    id       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    bls_code text NOT NULL UNIQUE,
    name_de  text NOT NULL,
    name_en  text NOT NULL,
    note     text
);

CREATE TABLE bls_nutrients
(
    id                  INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code                text NOT NULL UNIQUE,
    name_de             text NOT NULL,
    name_en             text NOT NULL,
    unit                text NOT NULL,
    sort_order          INT NOT NULL CHECK (sort_order > 0),
    formula             text,
    formula_application text
);

CREATE TABLE bls_nutrient_groups
(
    id      INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name_de text NOT NULL UNIQUE,
    name_en text NOT NULL
);

CREATE TABLE bls_nutrient_group_memberships
(
    nutrient_id       INT NOT NULL REFERENCES bls_nutrients (id) ON DELETE CASCADE,
    nutrient_group_id INT NOT NULL REFERENCES bls_nutrient_groups (id) ON DELETE CASCADE,
    PRIMARY KEY (nutrient_id, nutrient_group_id)
);

CREATE TABLE bls_food_nutrients
(
    food_id          INT NOT NULL REFERENCES bls_foods (id) ON DELETE CASCADE,
    nutrient_id      INT NOT NULL REFERENCES bls_nutrients (id) ON DELETE CASCADE,
    amount_per_100_g double precision,
    value_marker     text CHECK (value_marker IN ('-', 'TR', '<LOD', '<LOQ', '<LOD or <LOQ')),
    provenance       text,
    reference        text,
    PRIMARY KEY (food_id, nutrient_id),
    CHECK (amount_per_100_g IS NULL OR value_marker IS NULL)
);
CREATE INDEX idx_bls_food_nutrients_nutrient_amount
    ON bls_food_nutrients (nutrient_id, amount_per_100_g);

COMMENT ON TABLE bls_foods IS 'Bundeslebensmittelschlüssel (BLS), Version 4.0. Max Rubner-Institut, Karlsruhe, 2025.';
COMMENT ON COLUMN bls_food_nutrients.amount_per_100_g IS 'Menge pro 100 g essbarer Anteil. Die Einheit steht in bls_nutrients.unit.';

COMMIT;
