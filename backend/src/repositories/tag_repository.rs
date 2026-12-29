use crate::models::tag::TagCatalog;
use sqlx::{PgConnection, PgPool};

pub async fn list(pool: &PgPool) -> Result<TagCatalog, sqlx::Error> {
    let entity_types = sqlx::query_as("SELECT id, name FROM entity_types ORDER BY id")
        .fetch_all(pool)
        .await?;
    let tags = sqlx::query_as(
        "SELECT tag.id, tag.name, ARRAY(
             SELECT entity_type_id FROM tag_entity_types
             WHERE tag_id = tag.id ORDER BY entity_type_id
         ) AS entity_type_ids
         FROM tags tag ORDER BY tag.id",
    )
    .fetch_all(pool)
    .await?;

    Ok(TagCatalog { entity_types, tags })
}

pub async fn create(
    pool: &PgPool,
    name: &str,
    entity_type_ids: &[i32],
) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let id = sqlx::query_scalar("INSERT INTO tags (name) VALUES ($1) RETURNING id")
        .bind(name)
        .fetch_one(&mut *transaction)
        .await?;
    insert_entity_types(&mut transaction, id, entity_type_ids).await?;
    transaction.commit().await?;
    Ok(id)
}

pub async fn update(
    pool: &PgPool,
    id: i32,
    name: &str,
    entity_type_ids: &[i32],
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let result = sqlx::query("UPDATE tags SET name = $2 WHERE id = $1")
        .bind(id)
        .bind(name)
        .execute(&mut *transaction)
        .await?;
    if result.rows_affected() == 0 {
        return Ok(false);
    }

    sqlx::query("DELETE FROM tag_entity_types WHERE tag_id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    insert_entity_types(&mut transaction, id, entity_type_ids).await?;
    transaction.commit().await?;
    Ok(true)
}

async fn insert_entity_types(
    connection: &mut PgConnection,
    tag_id: i32,
    entity_type_ids: &[i32],
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO tag_entity_types (tag_id, entity_type_id)
         SELECT $1, entity_type_id FROM unnest($2::integer[]) AS selected(entity_type_id)
         ON CONFLICT (tag_id, entity_type_id) DO NOTHING",
    )
    .bind(tag_id)
    .bind(entity_type_ids)
    .execute(connection)
    .await?;
    Ok(())
}
