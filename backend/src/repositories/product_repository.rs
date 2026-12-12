use crate::models::entity::EntityType;
use crate::models::product::{
    ProductCategory, ProductDetails, ProductFields, ProductSummary, SaveProductSources,
    ShoppingListItem,
};
use crate::repositories::entity_repository;
use serde_json::Value;
use sqlx::types::Json;
use sqlx::{PgPool, Postgres, Transaction};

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

pub async fn list_products(pool: &PgPool) -> Result<Vec<ProductSummary>, sqlx::Error> {
    sqlx::query_as(
        "SELECT product.id, product.category_id, product.name,
                product.rating, product.rating_reason, product.image_id,
                sources.lowest_price, COALESCE(sources.entries, '[]'::jsonb) AS sources
         FROM products product
         CROSS JOIN LATERAL (
             SELECT MIN(source.price)::text AS lowest_price,
                    jsonb_agg(to_jsonb(source) || jsonb_build_object('price', source.price::text)
                              ORDER BY source.id) AS entries
             FROM product_sources source WHERE source.product_id = product.id
         ) sources
         ORDER BY product.name, product.id",
    )
    .fetch_all(pool)
    .await
}

pub async fn get_product(pool: &PgPool, id: i32) -> Result<Option<ProductDetails>, sqlx::Error> {
    sqlx::query_as(
        "SELECT product.id, product.category_id, product.name,
                product.rating, product.rating_reason, product.image_id,
                COALESCE((
                    SELECT jsonb_agg(to_jsonb(source) || jsonb_build_object('price', source.price::text) ORDER BY source.id)
                    FROM product_sources source WHERE source.product_id = product.id
                ), '[]'::jsonb) AS sources
         FROM products product WHERE product.id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await
}

pub async fn create_product(pool: &PgPool, fields: &ProductFields) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let id = entity_repository::create_entity(&mut transaction, EntityType::Product).await?;
    sqlx::query(
        "INSERT INTO products (id, category_id, name, rating, rating_reason)
         SELECT $1, category_id, name, rating, rating_reason
         FROM jsonb_populate_record(NULL::products, $2)",
    )
    .bind(id)
    .bind(Json(fields))
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(id)
}

pub async fn update_product(
    pool: &PgPool,
    id: i32,
    fields: &ProductFields,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let previous = sqlx::query_scalar::<_, Json<Value>>(
        "SELECT jsonb_build_object('rating', rating, 'rating_reason', rating_reason)
         FROM products WHERE id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?;
    let Some(previous) = previous else {
        return Ok(false);
    };

    let saved = sqlx::query_scalar::<_, Json<Value>>(
        "UPDATE products
         SET category_id = input.category_id, name = input.name,
             rating = input.rating, rating_reason = input.rating_reason
         FROM jsonb_populate_record(NULL::products, $2) AS input
         WHERE products.id = $1
         RETURNING jsonb_build_object('rating', products.rating, 'rating_reason', products.rating_reason)",
    )
    .bind(id)
    .bind(Json(fields))
    .fetch_one(&mut *transaction)
    .await?;

    record_field_changes(&mut transaction, id, previous, saved).await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn set_image<'e>(
    executor: impl sqlx::PgExecutor<'e>,
    id: i32,
    image_id: Option<i32>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE products SET image_id = $2 WHERE id = $1")
        .bind(id)
        .bind(image_id)
        .execute(executor)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_product(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let product = sqlx::query_scalar::<_, i32>("SELECT id FROM products WHERE id = $1 FOR UPDATE")
        .bind(id)
        .fetch_optional(&mut *transaction)
        .await?;
    if product.is_none() {
        return Ok(false);
    }

    let deleted = entity_repository::delete_entity(&mut *transaction, id, EntityType::Product).await?;
    transaction.commit().await?;
    Ok(deleted)
}

pub async fn update_product_sources(
    pool: &PgPool,
    product_id: i32,
    changes: &SaveProductSources,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let product = sqlx::query_scalar::<_, i32>("SELECT id FROM products WHERE id = $1 FOR UPDATE")
        .bind(product_id)
        .fetch_optional(&mut *transaction)
        .await?;
    if product.is_none() {
        return Ok(false);
    }

    if !changes.removed_source_ids.is_empty() {
        sqlx::query("DELETE FROM product_sources WHERE product_id = $1 AND id = ANY($2)")
            .bind(product_id)
            .bind(&changes.removed_source_ids)
            .execute(&mut *transaction)
            .await?;
    }

    for source in &changes.source_changes {
        if let Some(id) = source.id {
            let result = sqlx::query(
                "UPDATE product_sources SET name = $2, url = $3, price = $4::text::numeric
                 WHERE product_id = $1 AND id = $5",
            )
            .bind(product_id)
            .bind(&source.name)
            .bind(&source.url)
            .bind(&source.price)
            .bind(id)
            .execute(&mut *transaction)
            .await?;
            if result.rows_affected() == 0 {
                return Err(sqlx::Error::RowNotFound);
            }
        } else {
            sqlx::query(
                "INSERT INTO product_sources (product_id, name, url, price) VALUES ($1, $2, $3, $4::text::numeric)",
            )
            .bind(product_id)
            .bind(&source.name)
            .bind(&source.url)
            .bind(&source.price)
            .execute(&mut *transaction)
            .await?;
        }
    }
    transaction.commit().await?;
    Ok(true)
}

pub async fn list_shopping_items(pool: &PgPool) -> Result<Vec<ShoppingListItem>, sqlx::Error> {
    sqlx::query_as(
        "SELECT item.id, item.product_id, item.bls_food_id, COALESCE(product.name, food.name_de) AS name,
                item.quantity, item.quantity_unit
         FROM shopping_list_items item
         LEFT JOIN products product ON product.id = item.product_id
         LEFT JOIN bls_foods food ON food.id = item.bls_food_id
         WHERE item.status = 0
         ORDER BY item.id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn add_shopping_item(
    pool: &PgPool,
    product_id: Option<i32>,
    bls_food_id: Option<i32>,
) -> Result<Option<i32>, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO shopping_list_items (product_id, bls_food_id) VALUES ($1, $2)
         ON CONFLICT DO NOTHING RETURNING id",
    )
    .bind(product_id)
    .bind(bls_food_id)
    .fetch_optional(pool)
    .await
}

pub async fn set_shopping_quantity(
    pool: &PgPool,
    id: i32,
    quantity: Option<i32>,
    unit: Option<&str>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE shopping_list_items SET quantity = $2, quantity_unit = $3 WHERE id = $1 AND status = 0",
    )
    .bind(id)
    .bind(quantity)
    .bind(unit)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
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

async fn record_field_changes(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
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
    .bind(EntityType::Product as i32)
    .fetch_all(&mut **transaction)
    .await?;

    for (field_id, Json(old_value), Json(new_value)) in changes {
        entity_repository::create_field_version(
            transaction,
            id,
            EntityType::Product,
            field_id,
            old_value,
            new_value,
        )
        .await?;
    }

    Ok(())
}
