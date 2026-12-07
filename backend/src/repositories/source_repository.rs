use sqlx::PgPool;

use crate::models::source::{Source, SourceCategory};

pub async fn get_sources(pool: &PgPool) -> Result<Vec<Source>, sqlx::Error> {
    sqlx::query_as::<_, Source>(
        "SELECT id, title, url, file_path, category_id, favicon
         FROM sources
         ORDER BY created_at DESC, id",
    )
    .fetch_all(pool)
    .await
}

pub async fn get_node_sources(pool: &PgPool, node_id: i32) -> Result<Vec<Source>, sqlx::Error> {
    sqlx::query_as::<_, Source>(
        "SELECT sources.id, title, url, file_path, category_id, favicon
         FROM domain_node_sources
         JOIN sources ON sources.id = domain_node_sources.source_id
         WHERE domain_node_sources.domain_node_id = $1
         ORDER BY sources.created_at DESC, sources.id",
    )
    .bind(node_id)
    .fetch_all(pool)
    .await
}

pub async fn link_node_source(
    pool: &PgPool,
    node_id: i32,
    source_id: i32,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO domain_node_sources (domain_node_id, source_id)
         VALUES ($1, $2) ON CONFLICT DO NOTHING",
    )
    .bind(node_id)
    .bind(source_id)
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn unlink_node_source(
    pool: &PgPool,
    node_id: i32,
    source_id: i32,
) -> Result<(), sqlx::Error> {
    sqlx::query("DELETE FROM domain_node_sources WHERE domain_node_id = $1 AND source_id = $2")
        .bind(node_id)
        .bind(source_id)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn create_source(
    pool: &PgPool,
    title: &str,
    url: &str,
    category_id: Option<i32>,
    favicon: Option<&[u8]>,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO sources (title, url, category_id, favicon)
         VALUES ($1, $2, $3, $4)
         RETURNING id",
    )
    .bind(title)
    .bind(url)
    .bind(category_id)
    .bind(favicon)
    .fetch_one(pool)
    .await
}

pub async fn create_document_source(
    pool: &PgPool,
    title: &str,
    file_path: &str,
    category_id: Option<i32>,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO sources (title, file_path, category_id)
         VALUES ($1, $2, $3)
         RETURNING id",
    )
    .bind(title)
    .bind(file_path)
    .bind(category_id)
    .fetch_one(pool)
    .await
}

pub async fn delete_source(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM sources WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn update_source(
    pool: &PgPool,
    id: i32,
    title: &str,
    category_id: Option<i32>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE sources SET title = $2, category_id = $3 WHERE id = $1")
        .bind(id)
        .bind(title)
        .bind(category_id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn get_categories(pool: &PgPool) -> Result<Vec<SourceCategory>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM source_categories ORDER BY name, id")
        .fetch_all(pool)
        .await
}

pub async fn create_category(pool: &PgPool, name: &str) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO source_categories (name) VALUES ($1)")
        .bind(name)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_category(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE source_categories SET name = $2 WHERE id = $1")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_category(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM source_categories WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
