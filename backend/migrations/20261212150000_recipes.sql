BEGIN;

CREATE TABLE recipes
(
    id             INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name           text NOT NULL CHECK (btrim(name) <> ''),
    media_asset_id INT REFERENCES media_assets (id) ON DELETE SET NULL,
    servings       INT NOT NULL CHECK (servings >= 1)
);
CREATE INDEX idx_recipes_media_asset_id ON recipes (media_asset_id) WHERE media_asset_id IS NOT NULL;

CREATE TABLE recipe_ingredients
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    recipe_id   INT NOT NULL REFERENCES recipes (id) ON DELETE CASCADE,
    bls_food_id INT NOT NULL REFERENCES bls_foods (id) ON DELETE RESTRICT,
    weight_g    double precision NOT NULL CHECK (weight_g > 0 AND weight_g < 'Infinity'::double precision)
);
CREATE INDEX idx_recipe_ingredients_recipe_id ON recipe_ingredients (recipe_id, id);
CREATE INDEX idx_recipe_ingredients_bls_food_id ON recipe_ingredients (bls_food_id);

COMMIT;
