use crate::models::entity::EntityType;
use crate::models::music::{
    Genre, NewTrack, Rating, Track, TrackDetails, TrackEditDetails, TrackListItem, TrackOption,
    UpdateTrackRequest,
};
use crate::repositories::entity_repository;
use serde_json::json;
use sqlx::{PgPool, Postgres, Transaction};

const UNCLASSIFIED_RATING_ID: i32 = 0;

pub async fn list_tracks(pool: &PgPool) -> Result<Vec<TrackListItem>, sqlx::Error> {
    sqlx::query_as(
        "SELECT tracks.entity_id, tracks.title, tracks.duration, tracks.rating_id,
                tracks.genre_classification_rating_id,
                EXISTS (
                    SELECT 1 FROM entity_relations AS relation
                    JOIN persons ON persons.entity_id = CASE WHEN relation.source_entity_id = tracks.entity_id
                        THEN relation.target_entity_id ELSE relation.source_entity_id END
                    WHERE tracks.entity_id IN (relation.source_entity_id, relation.target_entity_id)
                ) AS has_artist,
                EXISTS (SELECT 1 FROM track_genre_assignments WHERE track_id = tracks.entity_id) AS has_genres,
                tracks.rating_id IS NOT NULL AS has_rating,
                tracks.needs_review, tracks.find_similar_tracks, tracks.find_original_version,
                tracks.explore_youtube_channel, music_channels.name AS channel_name, tracks.thumbnail,
                ARRAY(
                    SELECT music_genres.name
                    FROM track_genre_assignments
                    JOIN music_genres ON music_genres.id = track_genre_assignments.genre_id
                    WHERE track_genre_assignments.track_id = tracks.entity_id
                    ORDER BY music_genres.name, music_genres.id
                ) AS genres
         FROM tracks LEFT JOIN music_channels ON music_channels.id = tracks.channel_id
         ORDER BY tracks.title, tracks.entity_id",
    )
    .fetch_all(pool)
    .await
}

pub async fn list_ratings(pool: &PgPool) -> Result<Vec<Rating>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM music_ratings ORDER BY id")
        .fetch_all(pool)
        .await
}

pub async fn list_genre_parents(pool: &PgPool) -> Result<Vec<Genre>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, name, parent_id, is_parent FROM music_genres WHERE is_parent ORDER BY name, id",
    )
    .fetch_all(pool)
    .await
}

pub async fn create_genre(
    pool: &PgPool,
    name: &str,
    parent_id: Option<i32>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "INSERT INTO music_genres (name, parent_id)
         SELECT $1::text, $2::integer
         WHERE $2 IS NULL OR EXISTS (SELECT 1 FROM music_genres WHERE id = $2 AND is_parent)",
    )
    .bind(name)
    .bind(parent_id)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() == 1)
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

pub async fn track_edit_details(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Option<TrackEditDetails>, sqlx::Error> {
    let track = sqlx::query_as::<_, TrackDetails>(
        "SELECT tracks.title, tracks.youtube_id, tracks.rating_id, tracks.language_id, tracks.variant_id,
                tracks.genre_classification_rating_id,
                EXISTS (
                    SELECT 1 FROM entity_relations AS relation
                    JOIN persons ON persons.entity_id = CASE WHEN relation.source_entity_id = tracks.entity_id
                        THEN relation.target_entity_id ELSE relation.source_entity_id END
                    WHERE tracks.entity_id IN (relation.source_entity_id, relation.target_entity_id)
                ) AS has_artist,
                EXISTS (SELECT 1 FROM track_genre_assignments WHERE track_id = tracks.entity_id) AS has_genres,
                tracks.rating_id IS NOT NULL AS has_rating,
                tracks.parent_track_id, tracks.needs_review, tracks.find_similar_tracks,
                tracks.find_original_version, tracks.explore_youtube_channel, tracks.metadata,
                music_channels.name AS channel_name,
                music_channels.youtube_url AS channel_url, tracks.view_count, tracks.like_count,
                ARRAY(SELECT genre_id FROM track_genre_assignments WHERE track_id = tracks.entity_id) AS genre_ids,
                (SELECT COUNT(*) FROM playback_sessions WHERE track_id = tracks.entity_id) AS play_count,
                COALESCE((
                    SELECT SUM(segment.end_position_ms - segment.start_position_ms)::bigint
                    FROM playback_segments AS segment
                    JOIN playback_sessions AS session ON session.id = segment.session_id
                    WHERE session.track_id = tracks.entity_id
                ), 0) AS listening_duration_ms
         FROM tracks LEFT JOIN music_channels ON music_channels.id = tracks.channel_id
         WHERE tracks.entity_id = $1",
    )
    .bind(entity_id)
    .fetch_optional(pool)
    .await?;
    let Some(track) = track else { return Ok(None) };
    let ratings = list_ratings(pool).await?;
    let genre_classification_ratings =
        sqlx::query_as("SELECT id, name FROM genre_classification_ratings ORDER BY id")
            .fetch_all(pool)
            .await?;
    let languages =
        sqlx::query_as("SELECT id, display_name FROM music_languages ORDER BY display_name")
            .fetch_all(pool)
            .await?;
    let variants = sqlx::query_as("SELECT id, name FROM track_variants ORDER BY id")
        .fetch_all(pool)
        .await?;
    let parent_tracks = sqlx::query_as::<_, TrackOption>(
        "SELECT entity_id AS id, title FROM tracks WHERE entity_id <> $1 ORDER BY title, entity_id",
    )
    .bind(entity_id)
    .fetch_all(pool)
    .await?;
    let genres =
        sqlx::query_as("SELECT id, name, parent_id, is_parent FROM music_genres ORDER BY name, id")
            .fetch_all(pool)
            .await?;
    Ok(Some(TrackEditDetails {
        track,
        ratings,
        genre_classification_ratings,
        languages,
        variants,
        parent_tracks,
        genres,
    }))
}

pub async fn update_track(
    pool: &PgPool,
    entity_id: i32,
    fields: &UpdateTrackRequest,
) -> Result<bool, sqlx::Error> {
    let classification_rating_id = if fields.genre_ids.is_empty() {
        UNCLASSIFIED_RATING_ID
    } else {
        fields.genre_classification_rating_id
    };
    let mut transaction = pool.begin().await?;
    let result = sqlx::query(
        "UPDATE tracks SET title = $2, rating_id = $3, language_id = $4, needs_review = $5,
                           variant_id = $6, parent_track_id = $7, genre_classification_rating_id = $8,
                           find_similar_tracks = $9, find_original_version = $10, explore_youtube_channel = $11
         WHERE entity_id = $1",
    )
    .bind(entity_id)
    .bind(fields.title.trim())
    .bind(fields.rating_id)
    .bind(fields.language_id)
    .bind(fields.needs_review)
    .bind(fields.variant_id)
    .bind(fields.parent_track_id)
    .bind(classification_rating_id)
    .bind(fields.find_similar_tracks)
    .bind(fields.find_original_version)
    .bind(fields.explore_youtube_channel)
    .execute(&mut *transaction)
    .await?;
    if result.rows_affected() == 0 {
        return Ok(false);
    }
    sqlx::query("DELETE FROM track_genre_assignments WHERE track_id = $1")
        .bind(entity_id)
        .execute(&mut *transaction)
        .await?;
    sqlx::query(
        "INSERT INTO track_genre_assignments (track_id, genre_id)
         SELECT DISTINCT $1::integer, genre_id FROM UNNEST($2::integer[]) AS genres(genre_id)",
    )
    .bind(entity_id)
    .bind(&fields.genre_ids)
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn track_file_identity(
    transaction: &mut Transaction<'_, Postgres>,
    entity_id: i32,
) -> Result<Option<(String, String)>, sqlx::Error> {
    sqlx::query_as("SELECT youtube_id, file_path FROM tracks WHERE entity_id = $1")
        .bind(entity_id)
        .fetch_optional(&mut **transaction)
        .await
}

pub async fn lock_track_file(
    transaction: &mut Transaction<'_, Postgres>,
    youtube_id: &str,
) -> Result<(), sqlx::Error> {
    // Distinct YouTube IDs can name the same file on a case-insensitive filesystem.
    sqlx::query("SELECT pg_advisory_xact_lock($1, hashtext($2))")
        .bind(EntityType::Track as i32)
        .bind(youtube_id.to_ascii_lowercase())
        .execute(&mut **transaction)
        .await?;
    Ok(())
}

pub async fn create_track(
    transaction: &mut Transaction<'_, Postgres>,
    track: &NewTrack<'_>,
) -> Result<Option<Track>, sqlx::Error> {
    lock_track_file(transaction, track.youtube_id).await?;
    let channel_id: Option<i32> = if let Some(url) = track.channel_url {
        Some(
            sqlx::query_scalar(
                "INSERT INTO music_channels (youtube_url, name) VALUES ($1, $2)
                 ON CONFLICT (youtube_url) DO UPDATE SET name = COALESCE(EXCLUDED.name, music_channels.name)
                 RETURNING id",
            )
            .bind(url)
            .bind(track.channel_name)
            .fetch_one(&mut **transaction)
            .await?,
        )
    } else {
        None
    };
    let entity_id = entity_repository::create_entity(transaction, EntityType::Track).await?;
    sqlx::query_as(
        "INSERT INTO tracks (entity_id, youtube_id, title, duration, file_path, metadata, needs_review,
                             channel_id, view_count, like_count, thumbnail)
         VALUES ($1, $2, $3, $4, $5, $6, TRUE, $7, $8, $9, $10)
         ON CONFLICT (youtube_id) DO NOTHING
         RETURNING entity_id, title, rating_id, language_id, variant_id, parent_track_id,
                   youtube_id, file_path, duration, needs_review, metadata, channel_id, view_count, like_count,
                   find_similar_tracks, find_original_version, explore_youtube_channel,
                   genre_classification_rating_id, FALSE AS has_artist, FALSE AS has_genres,
                   rating_id IS NOT NULL AS has_rating",
    )
    .bind(entity_id)
    .bind(track.youtube_id)
    .bind(track.title)
    .bind(track.duration)
    .bind(track.file_path)
    .bind(json!({"original_title": track.title, "upload_date": track.upload_date}))
    .bind(channel_id)
    .bind(track.view_count)
    .bind(track.like_count)
    .bind(track.thumbnail)
    .fetch_optional(&mut **transaction)
    .await
}
