use serde_json::Value;
use sqlx::{PgConnection, PgPool, postgres::PgQueryResult};

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::self_image::EntryFields;
use crate::repositories::entity_repository;

const ENTITY_TYPES: [i32; 5] = [
    EntityType::Principle as i32,
    EntityType::PersonalRule as i32,
    EntityType::PersonalBoundary as i32,
    EntityType::SelfImageEntry as i32,
    EntityType::CharacterTrait as i32,
];

const LOCK_TRAIT: &str =
    "SELECT to_jsonb(t) FROM character_traits t JOIN entities e ON e.id = t.entity_id
                          WHERE e.id = $1 AND e.type_id = $2 FOR UPDATE OF e, t";

pub async fn list(pool: &PgPool) -> Result<Value, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT jsonb_build_object(
            'principles', COALESCE((
                SELECT jsonb_agg(to_jsonb(p) || jsonb_build_object('archived', e.archived_at IS NOT NULL)
                                 ORDER BY lower(p.name), p.entity_id)
                FROM principles p JOIN entities e ON e.id = p.entity_id
            ), '[]'::jsonb),
            'rules', COALESCE((
                SELECT jsonb_agg(to_jsonb(r) || jsonb_build_object('archived', e.archived_at IS NOT NULL)
                                 ORDER BY r.entity_id)
                FROM personal_rules r JOIN entities e ON e.id = r.entity_id
            ), '[]'::jsonb),
            'boundaries', COALESCE((
                SELECT jsonb_agg(to_jsonb(b) || jsonb_build_object('archived', e.archived_at IS NOT NULL)
                                 ORDER BY b.entity_id)
                FROM personal_boundaries b JOIN entities e ON e.id = b.entity_id
            ), '[]'::jsonb),
            'text_entries', COALESCE((
                SELECT jsonb_agg(to_jsonb(s) || jsonb_build_object('archived', e.archived_at IS NOT NULL)
                                 ORDER BY s.entity_id)
                FROM self_image_entries s JOIN entities e ON e.id = s.entity_id
            ), '[]'::jsonb),
            'character_traits', COALESCE((
                SELECT jsonb_agg(to_jsonb(t) || jsonb_build_object('archived', e.archived_at IS NOT NULL)
                                 ORDER BY lower(t.name), t.entity_id)
                FROM character_traits t JOIN entities e ON e.id = t.entity_id
            ), '[]'::jsonb)
        )",
    )
    .fetch_one(pool)
    .await
}

pub async fn create(pool: &PgPool, fields: &EntryFields) -> ApiResult<i32> {
    let mut tx = pool.begin().await?;
    let id = entity_repository::create_entity(&mut tx, fields.entity_type()).await?;
    save_fields(&mut tx, id, fields).await?;
    tx.commit().await?;
    Ok(id)
}

pub async fn update(pool: &PgPool, id: i32, fields: &EntryFields) -> ApiResult<()> {
    let (select, field_names): (_, &[_]) = match fields {
        EntryFields::Principle { .. } => (
            "SELECT to_jsonb(p) FROM principles p JOIN entities e ON e.id = p.entity_id
             WHERE e.id = $1 AND e.type_id = $2 FOR UPDATE OF e, p",
            &["name", "description"],
        ),
        EntryFields::Rule { .. } => (
            "SELECT to_jsonb(r) FROM personal_rules r JOIN entities e ON e.id = r.entity_id
             WHERE e.id = $1 AND e.type_id = $2 FOR UPDATE OF e, r",
            &["statement", "principle_id"],
        ),
        EntryFields::Boundary { .. } => (
            "SELECT to_jsonb(b) FROM personal_boundaries b JOIN entities e ON e.id = b.entity_id
             WHERE e.id = $1 AND e.type_id = $2 FOR UPDATE OF e, b",
            &[
                "statement",
                "principle_id",
                "initial_response",
                "repeated_response",
            ],
        ),
        EntryFields::TextEntry { .. } => (
            "SELECT to_jsonb(s) FROM self_image_entries s JOIN entities e ON e.id = s.entity_id
             WHERE e.id = $1 AND e.type_id = $2 FOR UPDATE OF e, s",
            &["content", "type"],
        ),
        EntryFields::CharacterTrait { .. } => (LOCK_TRAIT, &["name", "description", "status"]),
    };
    let entity_type = fields.entity_type();
    let mut tx = pool.begin().await?;
    let previous: Value = sqlx::query_scalar(select)
        .bind(id)
        .bind(entity_type as i32)
        .fetch_optional(&mut *tx)
        .await?
        .ok_or(ApiError::NotFound)?;

    let current = save_fields(&mut tx, id, fields).await?;
    for (index, &field) in field_names.iter().enumerate() {
        if previous[field] != current[field] {
            entity_repository::create_field_version(
                &mut tx,
                id,
                entity_type,
                index as i32 + 1,
                previous[field].clone(),
                current[field].clone(),
            )
            .await?;
        }
    }
    tx.commit().await?;
    Ok(())
}

async fn save_fields(
    connection: &mut PgConnection,
    id: i32,
    fields: &EntryFields,
) -> ApiResult<Value> {
    let result = match fields {
        EntryFields::Principle { name, description } => sqlx::query_scalar(
            "INSERT INTO principles (entity_id, name, description) VALUES ($1, $2, $3)
             ON CONFLICT (entity_id) DO UPDATE SET name = EXCLUDED.name, description = EXCLUDED.description
             RETURNING to_jsonb(principles)",
        )
        .bind(id)
        .bind(name.trim())
        .bind(optional_text(description)),
        EntryFields::Rule { statement, principle_id } => sqlx::query_scalar(
            "INSERT INTO personal_rules (entity_id, statement, principle_id) VALUES ($1, $2, $3)
             ON CONFLICT (entity_id) DO UPDATE SET statement = EXCLUDED.statement, principle_id = EXCLUDED.principle_id
             RETURNING to_jsonb(personal_rules)",
        )
        .bind(id)
        .bind(statement.trim())
        .bind(principle_id),
        EntryFields::Boundary { statement, principle_id, initial_response, repeated_response } => sqlx::query_scalar(
            "INSERT INTO personal_boundaries (entity_id, statement, principle_id, initial_response, repeated_response)
             VALUES ($1, $2, $3, $4, $5) ON CONFLICT (entity_id) DO UPDATE SET
                 statement = EXCLUDED.statement, principle_id = EXCLUDED.principle_id,
                 initial_response = EXCLUDED.initial_response, repeated_response = EXCLUDED.repeated_response
             RETURNING to_jsonb(personal_boundaries)",
        )
        .bind(id)
        .bind(statement.trim())
        .bind(principle_id)
        .bind(optional_text(initial_response))
        .bind(optional_text(repeated_response)),
        EntryFields::TextEntry { entry_type, content } => sqlx::query_scalar(
            "INSERT INTO self_image_entries (entity_id, type, content) VALUES ($1, $2, $3)
             ON CONFLICT (entity_id) DO UPDATE SET type = EXCLUDED.type, content = EXCLUDED.content
             RETURNING to_jsonb(self_image_entries)",
        )
        .bind(id)
        .bind(entry_type.as_str())
        .bind(content.trim()),
        EntryFields::CharacterTrait { name, description, status } => sqlx::query_scalar(
            "INSERT INTO character_traits (entity_id, name, description, status) VALUES ($1, $2, $3, $4)
             ON CONFLICT (entity_id) DO UPDATE SET name = EXCLUDED.name, description = EXCLUDED.description,
                 status = EXCLUDED.status
             RETURNING to_jsonb(character_traits)",
        )
        .bind(id)
        .bind(name.trim())
        .bind(optional_text(description))
        .bind(status),
    }
    .fetch_one(connection)
    .await;
    result.map_err(write_error)
}

fn optional_text(value: &Option<String>) -> Option<&str> {
    value
        .as_deref()
        .map(str::trim)
        .filter(|text| !text.is_empty())
}

fn write_error(error: sqlx::Error) -> ApiError {
    if let sqlx::Error::Database(database_error) = &error {
        if database_error.is_foreign_key_violation() {
            return match database_error.constraint() {
                Some("character_traits_status_fkey") => ApiError::BadRequest,
                _ => ApiError::Conflict,
            };
        }
    }
    error.into()
}

pub async fn set_trait_status(pool: &PgPool, id: i32, status: &str) -> ApiResult<()> {
    let entity_type = EntityType::CharacterTrait;
    let mut tx = pool.begin().await?;
    let previous: Value = sqlx::query_scalar(LOCK_TRAIT)
        .bind(id)
        .bind(entity_type as i32)
        .fetch_optional(&mut *tx)
        .await?
        .ok_or(ApiError::NotFound)?;

    if previous["status"].as_str() != Some(status) {
        sqlx::query("UPDATE character_traits SET status = $2 WHERE entity_id = $1")
            .bind(id)
            .bind(status)
            .execute(&mut *tx)
            .await
            .map_err(write_error)?;
        entity_repository::create_field_version(
            &mut tx,
            id,
            entity_type,
            3,
            previous["status"].clone(),
            Value::String(status.to_owned()),
        )
        .await?;
    }

    tx.commit().await?;
    Ok(())
}

pub async fn set_archived(pool: &PgPool, id: i32, archived: bool) -> ApiResult<()> {
    let result = sqlx::query(
        "UPDATE entities
         SET archived_at = CASE WHEN $2 THEN COALESCE(archived_at, NOW()) END,
             updated_at = CASE WHEN (archived_at IS NOT NULL) <> $2 THEN NOW() ELSE updated_at END
         WHERE id = $1 AND type_id = ANY($3)",
    )
    .bind(id)
    .bind(archived)
    .bind(&ENTITY_TYPES[..])
    .execute(pool)
    .await?;
    ensure_found(result)
}

pub async fn delete(pool: &PgPool, id: i32) -> ApiResult<()> {
    let result = sqlx::query("DELETE FROM entities WHERE id = $1 AND type_id = ANY($2)")
        .bind(id)
        .bind(&ENTITY_TYPES[..])
        .execute(pool)
        .await?;
    ensure_found(result)
}

fn ensure_found(result: PgQueryResult) -> ApiResult<()> {
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    Ok(())
}
