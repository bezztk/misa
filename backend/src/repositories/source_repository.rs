use sqlx::PgPool;

use crate::models::entity::EntityType;
use crate::models::source::Source;
use crate::repositories::entity_repository;

pub async fn get_sources(pool: &PgPool) -> Result<Vec<Source>, sqlx::Error> {
    list_sources(pool, None).await
}

pub async fn get_node_sources(pool: &PgPool, node_id: i32) -> Result<Vec<Source>, sqlx::Error> {
    list_sources(pool, Some(node_id)).await
}

async fn list_sources(pool: &PgPool, node_id: Option<i32>) -> Result<Vec<Source>, sqlx::Error> {
    sqlx::query_as::<_, Source>(
        "SELECT source.id, source.entity_id, source.title, source.url, source.file_path, source.favicon,
                ARRAY(
                    SELECT tag.name FROM entity_tags AS assignment
                    JOIN tags AS tag ON tag.id = assignment.tag_id
                    WHERE assignment.entity_id = source.entity_id AND (
                        tag.system_key IS NULL OR EXISTS (
                            SELECT 1 FROM tag_entity_types AS allowed
                            WHERE allowed.tag_id = tag.id AND allowed.entity_type_id = $2
                        )
                    )
                    ORDER BY lower(tag.name), tag.name, tag.id
                ) AS tags
         FROM sources AS source
         WHERE $1::integer IS NULL OR EXISTS (
             SELECT 1 FROM domain_node_sources AS link
             WHERE link.domain_node_id = $1 AND link.source_id = source.id
         )
         ORDER BY source.created_at DESC, source.id",
    )
    .bind(node_id)
    .bind(EntityType::Source as i32)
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
    url: Option<&str>,
    file_path: Option<&str>,
    favicon: Option<&[u8]>,
) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let entity_id = entity_repository::create_entity(&mut transaction, EntityType::Source).await?;
    let id = sqlx::query_scalar(
        "INSERT INTO sources (entity_id, title, url, file_path, favicon)
         VALUES ($1, $2, $3, $4, $5) RETURNING id",
    )
    .bind(entity_id)
    .bind(title)
    .bind(url)
    .bind(file_path)
    .bind(favicon)
    .fetch_one(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(id)
}

pub async fn delete_source(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "DELETE FROM entities WHERE id = (SELECT entity_id FROM sources WHERE id = $1)",
    )
    .bind(id)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn update_source(pool: &PgPool, id: i32, title: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE sources SET title = $2 WHERE id = $1")
        .bind(id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
