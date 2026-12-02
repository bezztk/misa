use crate::models::entity::EntityType;
use crate::models::music::{Track, TrackListItem};
use crate::repositories::entity_repository;
use serde_json::Value;
use sqlx::{PgPool, Postgres, Transaction};

pub async fn list_tracks(pool: &PgPool) -> Result<Vec<TrackListItem>, sqlx::Error> {
    sqlx::query_as("SELECT entity_id, title FROM tracks ORDER BY title, entity_id")
        .fetch_all(pool)
        .await
}

pub async fn track_file_path(pool: &PgPool, entity_id: i32) -> Result<Option<String>, sqlx::Error> {
    sqlx::query_scalar("SELECT file_path FROM tracks WHERE entity_id = $1")
        .bind(entity_id)
        .fetch_optional(pool)
        .await
}

pub async fn track_exists(pool: &PgPool, youtube_id: &str) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar("SELECT EXISTS (SELECT 1 FROM tracks WHERE youtube_id = $1)")
        .bind(youtube_id)
        .fetch_one(pool)
        .await
}

pub async fn create_track(
    transaction: &mut Transaction<'_, Postgres>,
    youtube_id: &str,
    title: &str,
    duration: i32,
    file_path: &str,
    metadata: &Value,
) -> Result<Option<Track>, sqlx::Error> {
    // Distinct YouTube IDs can name the same file on a case-insensitive filesystem.
    sqlx::query("SELECT pg_advisory_xact_lock($1, hashtext($2))")
        .bind(EntityType::Track as i32)
        .bind(youtube_id.to_ascii_lowercase())
        .execute(&mut **transaction)
        .await?;

    let entity_id = entity_repository::create_entity(transaction, EntityType::Track).await?;
    sqlx::query_as(
        "INSERT INTO tracks (entity_id, youtube_id, title, duration, file_path, metadata, needs_review)
         VALUES ($1, $2, $3, $4, $5, $6, TRUE)
         ON CONFLICT (youtube_id) DO NOTHING
         RETURNING entity_id, title, rating_id, youtube_id, file_path, duration, needs_review, metadata",
    )
    .bind(entity_id)
    .bind(youtube_id)
    .bind(title)
    .bind(duration)
    .bind(file_path)
    .bind(metadata)
    .fetch_optional(&mut **transaction)
    .await
}
