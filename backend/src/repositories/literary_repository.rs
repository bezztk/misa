use crate::models::literary_entry::SaveLiteraryEntry;
use serde_json::Value;
use sqlx::PgPool;
use sqlx::types::Json;

pub async fn get_collection(pool: &PgPool) -> Result<Value, sqlx::Error> {
    let Json(collection) = sqlx::query_scalar(
        "SELECT jsonb_build_object(
             'entries', (SELECT COALESCE(jsonb_agg(entry ORDER BY created_at DESC, id DESC), '[]')
                         FROM literary_entries entry),
             'categories', (SELECT COALESCE(jsonb_agg(category ORDER BY name, id), '[]')
                            FROM literary_categories category)
         )",
    )
    .fetch_one(pool)
    .await?;
    Ok(collection)
}

pub async fn save_entry(
    pool: &PgPool,
    id: Option<i32>,
    entry: &SaveLiteraryEntry,
) -> Result<bool, sqlx::Error> {
    let title = entry
        .title
        .as_deref()
        .map(str::trim)
        .filter(|s| !s.is_empty());
    let source = entry
        .source
        .as_deref()
        .map(str::trim)
        .filter(|s| !s.is_empty());
    let result = if let Some(id) = id {
        sqlx::query(
            "UPDATE literary_entries
             SET content = $1, title = $2, source = $3, category_id = $4
             WHERE id = $5 AND kind = $6",
        )
        .bind(&entry.content)
        .bind(title)
        .bind(source)
        .bind(entry.category_id)
        .bind(id)
        .bind(&entry.kind)
        .execute(pool)
        .await?
    } else {
        sqlx::query(
            "INSERT INTO literary_entries (kind, content, title, source, category_id)
             VALUES ($1, $2, $3, $4, $5)",
        )
        .bind(&entry.kind)
        .bind(&entry.content)
        .bind(title)
        .bind(source)
        .bind(entry.category_id)
        .execute(pool)
        .await?
    };
    Ok(result.rows_affected() > 0)
}

pub async fn delete_entry(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM literary_entries WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn create_category(pool: &PgPool, name: &str) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO literary_categories (name) VALUES ($1)")
        .bind(name)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_category(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE literary_categories SET name = $1 WHERE id = $2")
        .bind(name)
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_category(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM literary_categories WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
