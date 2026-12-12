use crate::models::dance::{
    DanceCard, DanceDetails, DanceFields, DanceGenre, DanceMasteryLevel, DanceTempo, DanceVideo,
};
use crate::models::entity::EntityType;
use crate::repositories::entity_repository;
use serde_json::json;
use sqlx::{PgConnection, PgPool};

const FIELD_NAMES: [&str; 5] = [
    "name",
    "is_favorite",
    "current_level_id",
    "target_level_id",
    "notes",
];

pub async fn genres(pool: &PgPool) -> Result<Vec<DanceGenre>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM dance_genres ORDER BY id")
        .fetch_all(pool)
        .await
}

pub async fn mastery_levels(pool: &PgPool) -> Result<Vec<DanceMasteryLevel>, sqlx::Error> {
    sqlx::query_as("SELECT id, name, description FROM dance_mastery_levels ORDER BY id")
        .fetch_all(pool)
        .await
}

pub async fn cards(pool: &PgPool, genre_id: Option<i32>) -> Result<Vec<DanceCard>, sqlx::Error> {
    sqlx::query_as(
        "SELECT d.entity_id, d.genre_id, t.code AS dance_type_code,
                d.name, d.is_favorite, d.current_level_id, d.target_level_id, d.notes,
                preview.asset_id AS thumbnail_asset_id,
                d.thumbnail_path IS NOT NULL AS has_thumbnail,
                EXISTS (
                    SELECT 1
                    FROM dance_recordings r
                    JOIN dance_videos v ON v.recording_id = r.id
                    JOIN dance_cameras c ON c.id = v.camera_id
                    JOIN media_assets a ON a.id = v.media_asset_id
                    WHERE r.dance_id = d.entity_id AND c.code = 'c01'
                      AND a.media_type = 'video' AND a.duration_ms > 0
                ) AS has_front_video
         FROM dances d
         JOIN dance_types t ON t.id = d.dance_type_id
         LEFT JOIN LATERAL (
             SELECT a.id AS asset_id
             FROM dance_recordings r
             JOIN dance_videos v ON v.recording_id = r.id
             JOIN dance_cameras c ON c.id = v.camera_id
             JOIN media_assets a ON a.id = v.media_asset_id
             WHERE r.dance_id = d.entity_id AND c.code IN ('c01', 'c02')
               AND a.media_type = 'video' AND a.thumbnail IS NOT NULL
             ORDER BY c.code, r.bpm, r.id
             LIMIT 1
         ) preview ON TRUE
         WHERE $1::integer IS NULL OR d.genre_id = $1
         ORDER BY d.genre_id, d.dance_type_id, d.choreography_code, d.entity_id",
    )
    .bind(genre_id)
    .fetch_all(pool)
    .await
}

pub async fn thumbnail_path(pool: &PgPool, entity_id: i32) -> Result<Option<String>, sqlx::Error> {
    let path: Option<Option<String>> =
        sqlx::query_scalar("SELECT thumbnail_path FROM dances WHERE entity_id = $1")
            .bind(entity_id)
            .fetch_optional(pool)
            .await?;
    Ok(path.flatten())
}

#[derive(sqlx::FromRow)]
pub struct ThumbnailSource {
    pub asset_id: i32,
    pub filename: String,
    pub duration_ms: i64,
}

pub async fn thumbnail_source(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Option<ThumbnailSource>, sqlx::Error> {
    sqlx::query_as(
        "SELECT a.id AS asset_id, a.filename, a.duration_ms
         FROM dance_recordings r
         JOIN dance_videos v ON v.recording_id = r.id
         JOIN dance_cameras c ON c.id = v.camera_id
         JOIN media_assets a ON a.id = v.media_asset_id
         WHERE r.dance_id = $1 AND c.code = 'c01'
           AND a.media_type = 'video' AND a.duration_ms > 0
         ORDER BY r.bpm, r.id
         LIMIT 1",
    )
    .bind(entity_id)
    .fetch_optional(pool)
    .await
}

pub async fn set_thumbnail_path(
    pool: &PgPool,
    entity_id: i32,
    path: &str,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE dances SET thumbnail_path = $2 WHERE entity_id = $1")
        .bind(entity_id)
        .bind(path)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn details(pool: &PgPool, entity_id: i32) -> Result<Option<DanceDetails>, sqlx::Error> {
    let Some(fields) = sqlx::query_as(
        "SELECT name, is_favorite, current_level_id, target_level_id, notes
         FROM dances WHERE entity_id = $1",
    )
    .bind(entity_id)
    .fetch_optional(pool)
    .await?
    else {
        return Ok(None);
    };

    #[derive(sqlx::FromRow)]
    struct TempoVideo {
        bpm: i32,
        #[sqlx(flatten)]
        video: DanceVideo,
    }

    let rows = sqlx::query_as::<_, TempoVideo>(
        "WITH videos AS (
             SELECT r.id AS recording_id, r.bpm, c.code AS camera, a.id AS asset_id,
                    a.width, a.height, a.duration_ms
             FROM dance_recordings r
             JOIN dance_videos v ON v.recording_id = r.id
             JOIN dance_cameras c ON c.id = v.camera_id
             JOIN media_assets a ON a.id = v.media_asset_id
             WHERE r.dance_id = $1 AND c.code IN ('c01', 'c02') AND a.media_type = 'video'
         ), selected AS (
             SELECT DISTINCT ON (bpm) bpm, recording_id
             FROM videos
             GROUP BY bpm, recording_id
             ORDER BY bpm, COUNT(*) DESC, recording_id
         )
         SELECT v.bpm, v.camera, v.asset_id, v.width, v.height, v.duration_ms
         FROM videos v JOIN selected s ON s.recording_id = v.recording_id
         ORDER BY v.bpm, v.camera",
    )
    .bind(entity_id)
    .fetch_all(pool)
    .await?;

    let mut tempos: Vec<DanceTempo> = Vec::new();
    for row in rows {
        if let Some(tempo) = tempos.last_mut().filter(|tempo| tempo.bpm == row.bpm) {
            tempo.videos.push(row.video);
        } else {
            tempos.push(DanceTempo {
                bpm: row.bpm,
                videos: vec![row.video],
            });
        }
    }
    Ok(Some(DanceDetails {
        entity_id,
        fields,
        tempos,
    }))
}

pub async fn update(
    pool: &PgPool,
    entity_id: i32,
    fields: &DanceFields,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let Some(previous) = sqlx::query_as::<_, DanceFields>(
        "SELECT name, is_favorite, current_level_id, target_level_id, notes
         FROM dances WHERE entity_id = $1 FOR UPDATE",
    )
    .bind(entity_id)
    .fetch_optional(&mut *transaction)
    .await?
    else {
        return Ok(false);
    };

    sqlx::query(
        "UPDATE dances
         SET name = $2, is_favorite = $3, current_level_id = $4, target_level_id = $5, notes = $6
         WHERE entity_id = $1",
    )
    .bind(entity_id)
    .bind(&fields.name)
    .bind(fields.is_favorite)
    .bind(fields.current_level_id)
    .bind(fields.target_level_id)
    .bind(&fields.notes)
    .execute(&mut *transaction)
    .await?;

    let old = json!(previous);
    let new = json!(fields);
    for (index, field) in FIELD_NAMES.into_iter().enumerate() {
        if old[field] != new[field] {
            entity_repository::create_field_version(
                &mut transaction,
                entity_id,
                EntityType::Dance,
                index as i32 + 1,
                old[field].clone(),
                new[field].clone(),
            )
            .await?;
        }
    }

    transaction.commit().await?;
    Ok(true)
}

#[derive(sqlx::FromRow)]
pub struct CatalogEntry {
    pub genre_id: i32,
    pub dance_type_id: i32,
    pub dance_entity_id: Option<i32>,
}

#[derive(sqlx::FromRow)]
pub struct RecordingVideo {
    pub camera_id: i32,
    pub asset_id: i32,
    pub filename: String,
}

pub async fn catalog_entry(
    connection: &mut PgConnection,
    genre: &str,
    dance_type: &str,
    choreography: &str,
) -> Result<Option<CatalogEntry>, sqlx::Error> {
    sqlx::query_as(
        "SELECT g.id AS genre_id, t.id AS dance_type_id, d.entity_id AS dance_entity_id
         FROM dance_genres g CROSS JOIN dance_types t
         LEFT JOIN dances d ON d.genre_id = g.id AND d.dance_type_id = t.id
                           AND d.choreography_code = $3
         WHERE g.code = $1 AND t.code = $2",
    )
    .bind(genre)
    .bind(dance_type)
    .bind(choreography)
    .fetch_optional(connection)
    .await
}

pub async fn cameras(connection: &mut PgConnection) -> Result<Vec<(String, i32)>, sqlx::Error> {
    sqlx::query_as("SELECT code, id FROM dance_cameras")
        .fetch_all(connection)
        .await
}

pub async fn find_recording(
    connection: &mut PgConnection,
    dance_entity_id: i32,
    dancer: &str,
    music: &str,
) -> Result<Option<i32>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT id FROM dance_recordings WHERE dance_id = $1 AND dancer_code = $2 AND music_code = $3",
    )
    .bind(dance_entity_id)
    .bind(dancer)
    .bind(music)
    .fetch_optional(connection)
    .await
}

pub async fn recording_videos(
    connection: &mut PgConnection,
    recording_id: i32,
) -> Result<Vec<RecordingVideo>, sqlx::Error> {
    sqlx::query_as(
        "SELECT v.camera_id, a.id AS asset_id, a.filename
         FROM dance_videos v JOIN media_assets a ON a.id = v.media_asset_id
         WHERE v.recording_id = $1",
    )
    .bind(recording_id)
    .fetch_all(connection)
    .await
}

pub async fn insert_dance(
    connection: &mut PgConnection,
    entry: &CatalogEntry,
    choreography: &str,
    name: &str,
) -> Result<i32, sqlx::Error> {
    let entity_id = entity_repository::create_entity(connection, EntityType::Dance).await?;
    sqlx::query(
        "INSERT INTO dances (entity_id, genre_id, dance_type_id, choreography_code, name)
         VALUES ($1, $2, $3, $4, $5)",
    )
    .bind(entity_id)
    .bind(entry.genre_id)
    .bind(entry.dance_type_id)
    .bind(choreography)
    .bind(name)
    .execute(connection)
    .await?;
    Ok(entity_id)
}

pub async fn insert_recording(
    connection: &mut PgConnection,
    dance_entity_id: i32,
    dancer: &str,
    music: &str,
    bpm: i32,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO dance_recordings (dance_id, dancer_code, music_code, bpm)
         VALUES ($1, $2, $3, $4) RETURNING id",
    )
    .bind(dance_entity_id)
    .bind(dancer)
    .bind(music)
    .bind(bpm)
    .fetch_one(connection)
    .await
}

pub async fn insert_video(
    connection: &mut PgConnection,
    recording_id: i32,
    camera_id: i32,
    asset_id: i32,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO dance_videos (recording_id, camera_id, media_asset_id) VALUES ($1, $2, $3)",
    )
    .bind(recording_id)
    .bind(camera_id)
    .bind(asset_id)
    .execute(connection)
    .await?;
    Ok(())
}
