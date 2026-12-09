use crate::models::dance::{DanceCard, DanceDetails, DanceGenre, DanceTempo, DanceVideo};
use sqlx::{PgConnection, PgPool};

pub async fn genres(pool: &PgPool) -> Result<Vec<DanceGenre>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM dance_genres ORDER BY id")
        .fetch_all(pool)
        .await
}

pub async fn cards(pool: &PgPool, genre_id: Option<i32>) -> Result<Vec<DanceCard>, sqlx::Error> {
    sqlx::query_as(
        "SELECT d.id, d.name, preview.asset_id AS thumbnail_asset_id
         FROM dances d
         LEFT JOIN LATERAL (
             SELECT a.id AS asset_id
             FROM dance_recordings r
             JOIN dance_videos v ON v.recording_id = r.id
             JOIN dance_cameras c ON c.id = v.camera_id
             JOIN media_assets a ON a.id = v.media_asset_id
             WHERE r.dance_id = d.id AND c.code IN ('c01', 'c02')
               AND a.media_type = 'video' AND a.thumbnail IS NOT NULL
             ORDER BY c.code, r.bpm, r.id
             LIMIT 1
         ) preview ON TRUE
         WHERE $1::integer IS NULL OR d.genre_id = $1
         ORDER BY d.genre_id, d.dance_type_id, d.choreography_code, d.id",
    )
    .bind(genre_id)
    .fetch_all(pool)
    .await
}

pub async fn details(pool: &PgPool, id: i32) -> Result<Option<DanceDetails>, sqlx::Error> {
    let Some(name) = sqlx::query_scalar("SELECT name FROM dances WHERE id = $1")
        .bind(id)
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
    .bind(id)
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
    Ok(Some(DanceDetails { name, tempos }))
}

#[derive(sqlx::FromRow)]
pub struct CatalogEntry {
    pub genre_id: i32,
    pub dance_type_id: i32,
    pub dance_id: Option<i32>,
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
        "SELECT g.id AS genre_id, t.id AS dance_type_id, d.id AS dance_id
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
    dance_id: i32,
    dancer: &str,
    music: &str,
) -> Result<Option<i32>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT id FROM dance_recordings WHERE dance_id = $1 AND dancer_code = $2 AND music_code = $3",
    )
    .bind(dance_id)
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
    sqlx::query_scalar(
        "INSERT INTO dances (genre_id, dance_type_id, choreography_code, name)
         VALUES ($1, $2, $3, $4) RETURNING id",
    )
    .bind(entry.genre_id)
    .bind(entry.dance_type_id)
    .bind(choreography)
    .bind(name)
    .fetch_one(connection)
    .await
}

pub async fn insert_recording(
    connection: &mut PgConnection,
    dance_id: i32,
    dancer: &str,
    music: &str,
    bpm: i32,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO dance_recordings (dance_id, dancer_code, music_code, bpm)
         VALUES ($1, $2, $3, $4) RETURNING id",
    )
    .bind(dance_id)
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
