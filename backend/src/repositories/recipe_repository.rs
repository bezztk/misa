use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::recipe::{Recipe, RecipeDetails, RecipeIngredient, RecipeListEntry, SaveRecipe};

macro_rules! with_nutrient_totals {
    ($inputs:literal, $result:literal $(,)?) => {
        concat!(
            $inputs,
            ", totals AS (
                 SELECT i.recipe_id, n.id AS nutrient_id,
                        sum(v.amount_per_100_g * (i.weight_g / 100.0)) AS amount
                 FROM ingredients i
                 CROSS JOIN nutrients n
                 LEFT JOIN bls_food_nutrients v
                   ON v.food_id = i.bls_food_id AND v.nutrient_id = n.id
                 GROUP BY i.recipe_id, n.id
                 HAVING count(v.amount_per_100_g) = count(*)
             ) ",
            $result
        )
    };
}

pub async fn list(pool: &PgPool, query: Option<&str>) -> Result<Vec<RecipeListEntry>, sqlx::Error> {
    let sql = with_nutrient_totals!(
        "WITH matches AS (
             SELECT id, name, media_asset_id, servings FROM recipes
             WHERE $1::text IS NULL OR strpos(lower(name), lower($1)) > 0
         ), ingredients AS (
             SELECT i.recipe_id, i.bls_food_id, i.weight_g
             FROM recipe_ingredients i JOIN matches r ON r.id = i.recipe_id
         ), nutrients AS (
             SELECT id, code FROM bls_nutrients WHERE code IN ('ENERCC', 'PROT625', 'FAT', 'CHO')
         )",
        ", macros AS (
             SELECT t.recipe_id,
                    max(t.amount) FILTER (WHERE n.code = 'ENERCC') AS kilocalories,
                    max(t.amount) FILTER (WHERE n.code = 'PROT625') AS protein,
                    max(t.amount) FILTER (WHERE n.code = 'FAT') AS fat,
                    max(t.amount) FILTER (WHERE n.code = 'CHO') AS carbohydrates
             FROM totals t JOIN nutrients n ON n.id = t.nutrient_id
             GROUP BY t.recipe_id
         )
         SELECT r.id, r.name, r.media_asset_id, r.servings,
                m.kilocalories, m.protein, m.fat, m.carbohydrates
         FROM matches r LEFT JOIN macros m ON m.recipe_id = r.id
         ORDER BY r.name, r.id"
    );
    sqlx::query_as(sql).bind(query).fetch_all(pool).await
}

pub async fn details(pool: &PgPool, id: i32) -> ApiResult<RecipeDetails> {
    let mut tx = pool.begin().await?;
    // Keep the recipe, ingredient list and nutrient totals on the same snapshot.
    sqlx::query("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ READ ONLY")
        .execute(&mut *tx)
        .await?;
    let recipe: Recipe =
        sqlx::query_as("SELECT id, name, media_asset_id, servings FROM recipes WHERE id = $1")
            .bind(id)
            .fetch_optional(&mut *tx)
            .await?
            .ok_or(ApiError::NotFound)?;

    let ingredients: Vec<RecipeIngredient> = sqlx::query_as(
        "SELECT i.id, i.bls_food_id, f.name_de AS name, i.weight_g
         FROM recipe_ingredients i JOIN bls_foods f ON f.id = i.bls_food_id
         WHERE i.recipe_id = $1 ORDER BY i.id",
    )
    .bind(id)
    .fetch_all(&mut *tx)
    .await?;
    let sql = with_nutrient_totals!(
        "WITH ingredients AS (
             SELECT recipe_id, bls_food_id, weight_g FROM recipe_ingredients WHERE recipe_id = $1
         ), nutrients AS (
             SELECT id FROM bls_nutrients
         )",
        "SELECT n.code, n.name_de, n.unit, t.amount AS amount_total,
                t.amount / $2::int AS amount_per_serving,
                COALESCE((
                    SELECT jsonb_agg(jsonb_build_object('name_de', g.name_de, 'name_en', g.name_en)
                                     ORDER BY g.name_de)
                    FROM bls_nutrient_group_memberships m
                    JOIN bls_nutrient_groups g ON g.id = m.nutrient_group_id
                    WHERE m.nutrient_id = n.id
                ), '[]'::jsonb) AS groups
         FROM bls_nutrients n
         LEFT JOIN totals t ON t.nutrient_id = n.id
         ORDER BY n.sort_order, n.code"
    );
    let components = sqlx::query_as(sql)
        .bind(id)
        .bind(recipe.servings)
        .fetch_all(&mut *tx)
        .await?;
    tx.commit().await?;

    Ok(RecipeDetails {
        recipe,
        total_weight_g: ingredients
            .iter()
            .map(|ingredient| ingredient.weight_g)
            .sum(),
        ingredients,
        components,
    })
}

fn save_error(error: sqlx::Error) -> ApiError {
    if error
        .as_database_error()
        .is_some_and(|error| error.is_foreign_key_violation())
    {
        return ApiError::BadRequest;
    }
    error.into()
}

pub async fn save(pool: &PgPool, id: Option<i32>, recipe: &SaveRecipe) -> ApiResult<i32> {
    let mut tx = pool.begin().await?;
    if let Some(media_id) = recipe.media_asset_id {
        let is_image: bool = sqlx::query_scalar(
            "SELECT EXISTS (SELECT 1 FROM media_assets WHERE entity_id = $1 AND media_type = 'image')",
        )
        .bind(media_id)
        .fetch_one(&mut *tx)
        .await?;
        if !is_image {
            return Err(ApiError::BadRequest);
        }
    }

    let name = recipe.name.trim();
    let id = if let Some(id) = id {
        sqlx::query_scalar(
            "UPDATE recipes SET name = $1, media_asset_id = $2, servings = $3
             WHERE id = $4 RETURNING id",
        )
        .bind(name)
        .bind(recipe.media_asset_id)
        .bind(recipe.servings)
        .bind(id)
        .fetch_optional(&mut *tx)
        .await
        .map_err(save_error)?
        .ok_or(ApiError::NotFound)?
    } else {
        sqlx::query_scalar(
            "INSERT INTO recipes (name, media_asset_id, servings) VALUES ($1, $2, $3) RETURNING id",
        )
        .bind(name)
        .bind(recipe.media_asset_id)
        .bind(recipe.servings)
        .fetch_one(&mut *tx)
        .await
        .map_err(save_error)?
    };

    sqlx::query("DELETE FROM recipe_ingredients WHERE recipe_id = $1")
        .bind(id)
        .execute(&mut *tx)
        .await?;
    let (foods, weights): (Vec<_>, Vec<_>) = recipe
        .ingredients
        .iter()
        .map(|ingredient| (ingredient.bls_food_id, ingredient.weight_g))
        .unzip();
    sqlx::query(
        "INSERT INTO recipe_ingredients (recipe_id, bls_food_id, weight_g)
         SELECT $1, food_id, weight FROM unnest($2::int[], $3::double precision[])
             WITH ORDINALITY AS ingredient(food_id, weight, position)
         ORDER BY position",
    )
    .bind(id)
    .bind(foods)
    .bind(weights)
    .execute(&mut *tx)
    .await
    .map_err(save_error)?;
    tx.commit().await?;
    Ok(id)
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM recipes WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
