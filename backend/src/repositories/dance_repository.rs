use sqlx::PgConnection;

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
