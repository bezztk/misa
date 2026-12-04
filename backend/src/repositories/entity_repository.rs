use crate::models::entity::{EntityFieldVersion, EntityRatings, EntityRatingsUpdate, EntityType};
use serde_json::Value;
use sqlx::{PgConnection, PgPool, Postgres, Transaction};

pub async fn get_ratings(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Option<EntityRatings>, sqlx::Error> {
    sqlx::query_as("SELECT importance_id, urgency_id FROM entities WHERE id = $1")
        .bind(entity_id)
        .fetch_optional(pool)
        .await
}

pub async fn update_ratings(
    pool: &PgPool,
    entity_id: i32,
    ratings: &EntityRatingsUpdate,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE entities
         SET importance_id = CASE WHEN $2 THEN $3 ELSE importance_id END,
             urgency_id = CASE WHEN $4 THEN $5 ELSE urgency_id END,
             updated_at = NOW()
         WHERE id = $1",
    )
    .bind(entity_id)
    .bind(ratings.importance_id.is_some())
    .bind(ratings.importance_id.flatten())
    .bind(ratings.urgency_id.is_some())
    .bind(ratings.urgency_id.flatten())
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn get_field_versions(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Vec<EntityFieldVersion>, sqlx::Error> {
    sqlx::query_as::<_, EntityFieldVersion>(
        "SELECT version.version,
                field.name AS field_name,
                version.old_value,
                version.new_value,
                version.changed_at
         FROM entity_field_versions version
         JOIN entity_fields field ON field.id = version.field_id
         WHERE version.entity_id = $1
         ORDER BY version.version DESC",
    )
    .bind(entity_id)
    .fetch_all(pool)
    .await
}

pub async fn create_entity(
    connection: &mut PgConnection,
    entity_type: EntityType,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("INSERT INTO entities (type_id) VALUES ($1) RETURNING id")
        .bind(entity_type as i32)
        .fetch_one(connection)
        .await
}

pub async fn delete_entity<'e>(
    executor: impl sqlx::Executor<'e, Database = Postgres>,
    id: i32,
    entity_type: EntityType,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM entities WHERE id = $1 AND type_id = $2")
        .bind(id)
        .bind(entity_type as i32)
        .execute(executor)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn create_field_version(
    transaction: &mut Transaction<'_, Postgres>,
    entity_id: i32,
    entity_type: EntityType,
    field_type_id: i32,
    old_value: Value,
    new_value: Value,
) -> Result<(), sqlx::Error> {
    sqlx::query_scalar::<_, i32>(
        "WITH updated_entity AS (
             UPDATE entities
             SET version = version + 1, updated_at = NOW()
             WHERE id = $1 AND type_id = $2
             RETURNING version
         )
         INSERT INTO entity_field_versions
             (entity_id, version, field_id, old_value, new_value)
         SELECT $1, updated_entity.version, entity_fields.id, $4, $5
         FROM updated_entity
         JOIN entity_fields
           ON entity_fields.entity_type_id = $2
          AND entity_fields.field_type_id = $3
         RETURNING version",
    )
    .bind(entity_id)
    .bind(entity_type as i32)
    .bind(field_type_id)
    .bind(old_value)
    .bind(new_value)
    .fetch_one(&mut **transaction)
    .await?;

    Ok(())
}
