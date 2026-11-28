use crate::models::entity::{EntityFieldVersion, EntityType};
use serde_json::Value;
use sqlx::{PgConnection, PgPool, Postgres, Transaction};

pub async fn get_field_versions(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Vec<EntityFieldVersion>, sqlx::Error> {
    sqlx::query_as::<_, EntityFieldVersion>(
        "SELECT version.version,
                version.version_group_id,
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

pub async fn create_field_version(
    transaction: &mut Transaction<'_, Postgres>,
    entity_id: i32,
    entity_type: EntityType,
    field_type_id: i32,
    old_value: Value,
    new_value: Value,
) -> Result<i32, sqlx::Error> {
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
    .await
}

pub async fn create_field_version_group(
    transaction: &mut Transaction<'_, Postgres>,
    entity_id: i32,
    entity_type: EntityType,
    changes: Vec<(i32, Value, Value)>,
) -> Result<(), sqlx::Error> {
    let mut first_version = None;
    for (field_type_id, old_value, new_value) in changes {
        let version = create_field_version(
            transaction,
            entity_id,
            entity_type,
            field_type_id,
            old_value,
            new_value,
        )
        .await?;
        first_version.get_or_insert(version);
    }
    if let Some(group_id) = first_version {
        sqlx::query(
            "UPDATE entity_field_versions SET version_group_id = $2
             WHERE entity_id = $1 AND version >= $2",
        )
        .bind(entity_id)
        .bind(group_id)
        .execute(&mut **transaction)
        .await?;
    }
    Ok(())
}
