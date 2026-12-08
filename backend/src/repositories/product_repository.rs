use crate::models::entity::EntityType;
use crate::models::product::{
    FoodItem, FoodItemFields, Product, ProductCategory, SaveProduct, ShoppingListItem,
};
use crate::repositories::entity_repository;
use serde_json::Value;
use sqlx::types::Json;
use sqlx::{PgConnection, PgPool, Postgres, Transaction};

pub async fn list_categories(pool: &PgPool) -> Result<Vec<ProductCategory>, sqlx::Error> {
    sqlx::query_as("SELECT id, parent_id, name FROM product_categories ORDER BY name, id")
        .fetch_all(pool)
        .await
}

pub async fn create_category(pool: &PgPool, name: &str, parent_id: Option<i32>) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("INSERT INTO product_categories (name, parent_id) VALUES ($1, $2) RETURNING id")
        .bind(name)
        .bind(parent_id)
        .fetch_one(pool)
        .await
}

pub async fn update_category(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE product_categories SET name = $2 WHERE id = $1")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_category(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM product_categories WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn list_products(pool: &PgPool) -> Result<Vec<Product>, sqlx::Error> {
    let rows = sqlx::query_scalar::<_, Json<Product>>(
        "SELECT to_jsonb(products) FROM products ORDER BY name, id",
    )
    .fetch_all(pool)
    .await?;
    Ok(rows.into_iter().map(|Json(product)| product).collect())
}

pub async fn get_product(pool: &PgPool, id: i32) -> Result<Option<Product>, sqlx::Error> {
    let row = sqlx::query_scalar::<_, Json<Product>>(
        "SELECT to_jsonb(products) FROM products WHERE id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await?;
    Ok(row.map(|Json(product)| product))
}

pub async fn create_product(pool: &PgPool, product: &SaveProduct) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let id = entity_repository::create_entity(&mut transaction, EntityType::Product).await?;
    sqlx::query(
        "INSERT INTO products (id, category_id, name, brand, gtin, image_id, price, rating, rating_reason)
         SELECT $1, category_id, name, brand, gtin, image_id, price, rating, rating_reason
         FROM jsonb_populate_record(NULL::products, $2)",
    )
    .bind(id)
    .bind(Json(&product.fields))
    .execute(&mut *transaction)
    .await?;
    if let Some(nutrition) = &product.nutrition {
        write_food_item(&mut transaction, id, nutrition).await?;
    }
    transaction.commit().await?;
    Ok(id)
}

pub async fn update_product(
    pool: &PgPool,
    id: i32,
    product: &SaveProduct,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let previous = sqlx::query_scalar::<_, Json<Value>>(
        "SELECT to_jsonb(products) FROM products WHERE id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?;
    let Some(previous) = previous else {
        return Ok(false);
    };

    let saved = sqlx::query_scalar::<_, Json<Value>>(
        "UPDATE products
         SET category_id = input.category_id, name = input.name, brand = input.brand,
             gtin = input.gtin, image_id = input.image_id, price = input.price,
             rating = input.rating, rating_reason = input.rating_reason
         FROM jsonb_populate_record(NULL::products, $2) AS input
         WHERE products.id = $1
         RETURNING to_jsonb(products)",
    )
    .bind(id)
    .bind(Json(&product.fields))
    .fetch_one(&mut *transaction)
    .await?;

    record_field_changes(&mut transaction, id, EntityType::Product, previous, saved).await?;
    if let Some(nutrition) = &product.nutrition {
        write_food_item(&mut transaction, id, nutrition).await?;
    }
    transaction.commit().await?;
    Ok(true)
}

pub async fn image_exists(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT EXISTS (SELECT 1 FROM media_assets WHERE id = $1 AND media_type = 'image')",
    )
    .bind(id)
    .fetch_one(pool)
    .await
}

pub async fn delete_product(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    if !lock_product(&mut transaction, id).await? {
        return Ok(false);
    }

    remove_food_item(&mut transaction, id).await?;
    if !entity_repository::delete_entity(&mut *transaction, id, EntityType::Product).await? {
        return Ok(false);
    }
    transaction.commit().await?;
    Ok(true)
}

pub async fn get_food_item(
    pool: &PgPool,
    product_id: i32,
) -> Result<Option<FoodItem>, sqlx::Error> {
    let row = sqlx::query_scalar::<_, Json<FoodItem>>(
        "SELECT to_jsonb(food_items) FROM food_items WHERE product_id = $1",
    )
    .bind(product_id)
    .fetch_optional(pool)
    .await?;
    Ok(row.map(|Json(item)| item))
}

pub async fn save_food_item(
    pool: &PgPool,
    product_id: i32,
    food_item: &FoodItemFields,
) -> Result<Option<(i32, bool)>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    if !lock_product(&mut transaction, product_id).await? {
        return Ok(None);
    }

    let result = write_food_item(&mut transaction, product_id, food_item).await?;
    transaction.commit().await?;
    Ok(Some(result))
}

async fn write_food_item(
    transaction: &mut Transaction<'_, Postgres>,
    product_id: i32,
    food_item: &FoodItemFields,
) -> Result<(i32, bool), sqlx::Error> {
    let previous = sqlx::query_as::<_, (i32, Json<Value>)>(
        "SELECT id, to_jsonb(food_items) FROM food_items WHERE product_id = $1",
    )
    .bind(product_id)
    .fetch_optional(&mut **transaction)
    .await?;
    let id = match &previous {
        Some((id, _)) => *id,
        None => entity_repository::create_entity(transaction, EntityType::FoodItem).await?,
    };

    let saved = sqlx::query_scalar::<_, Json<Value>>(
        "INSERT INTO food_items (id, product_id, reference_unit, energy_kcal, fat, saturated_fat,
                                 carbohydrates, sugars, protein, salt, fiber)
         SELECT $1, $2, reference_unit, energy_kcal, fat, saturated_fat,
                carbohydrates, sugars, protein, salt, fiber
         FROM jsonb_populate_record(NULL::food_items, $3)
         ON CONFLICT (id) DO UPDATE SET
             reference_unit = EXCLUDED.reference_unit, energy_kcal = EXCLUDED.energy_kcal,
             fat = EXCLUDED.fat, saturated_fat = EXCLUDED.saturated_fat,
             carbohydrates = EXCLUDED.carbohydrates, sugars = EXCLUDED.sugars,
             protein = EXCLUDED.protein, salt = EXCLUDED.salt, fiber = EXCLUDED.fiber
         RETURNING to_jsonb(food_items)",
    )
    .bind(id)
    .bind(product_id)
    .bind(Json(food_item))
    .fetch_one(&mut **transaction)
    .await?;

    let created = previous.is_none();
    if let Some((_, previous)) = previous {
        record_field_changes(transaction, id, EntityType::FoodItem, previous, saved).await?;
    }

    Ok((id, created))
}

pub async fn list_shopping_items(pool: &PgPool) -> Result<Vec<ShoppingListItem>, sqlx::Error> {
    sqlx::query_as(
        "SELECT item.id, item.product_id, product.name, product.brand
         FROM shopping_list_items item
         JOIN products product ON product.id = item.product_id
         WHERE item.status = 0
         ORDER BY item.id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn add_shopping_item(pool: &PgPool, product_id: i32) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("INSERT INTO shopping_list_items (product_id) VALUES ($1) RETURNING id")
        .bind(product_id)
        .fetch_one(pool)
        .await
}

pub async fn finish_shopping_item(
    pool: &PgPool,
    id: i32,
    status: i32,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE shopping_list_items SET status = $2 WHERE id = $1 AND status IN (0, $2)",
    )
    .bind(id)
    .bind(status)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_food_item(pool: &PgPool, product_id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    if !lock_product(&mut transaction, product_id).await? {
        return Ok(false);
    }
    let removed = remove_food_item(&mut transaction, product_id).await?;
    transaction.commit().await?;
    Ok(removed)
}

async fn record_field_changes(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
    entity_type: EntityType,
    previous: Json<Value>,
    saved: Json<Value>,
) -> Result<(), sqlx::Error> {
    // PostgreSQL compares JSON numbers by value, including different decimal scales.
    let changes = sqlx::query_as::<_, (i32, Json<Value>, Json<Value>)>(
        "SELECT field_type_id, $1::jsonb -> name, $2::jsonb -> name
         FROM entity_fields
         WHERE entity_type_id = $3
           AND ($1::jsonb -> name) IS DISTINCT FROM ($2::jsonb -> name)
         ORDER BY field_type_id",
    )
    .bind(previous)
    .bind(saved)
    .bind(entity_type as i32)
    .fetch_all(&mut **transaction)
    .await?;

    for (field_id, Json(old_value), Json(new_value)) in changes {
        entity_repository::create_field_version(
            transaction,
            id,
            entity_type,
            field_id,
            old_value,
            new_value,
        )
        .await?;
    }

    Ok(())
}

async fn lock_product(connection: &mut PgConnection, id: i32) -> Result<bool, sqlx::Error> {
    let id = sqlx::query_scalar::<_, i32>("SELECT id FROM products WHERE id = $1 FOR UPDATE")
        .bind(id)
        .fetch_optional(connection)
        .await?;
    Ok(id.is_some())
}

async fn remove_food_item(
    connection: &mut PgConnection,
    product_id: i32,
) -> Result<bool, sqlx::Error> {
    let id = sqlx::query_scalar::<_, i32>("SELECT id FROM food_items WHERE product_id = $1")
        .bind(product_id)
        .fetch_optional(&mut *connection)
        .await?;
    match id {
        Some(id) => entity_repository::delete_entity(connection, id, EntityType::FoodItem).await,
        None => Ok(false),
    }
}
