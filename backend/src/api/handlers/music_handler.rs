use crate::api::error::{ApiError, ApiResult};
use crate::models::music::{ImportTrackRequest, Track, TrackListItem};
use crate::repositories::music_repository;
use crate::services::{file_storage, music_service};
use axum::{
    Json,
    body::Body,
    extract::{Path, State},
    http::{StatusCode, header},
    response::Response,
};
use sqlx::PgPool;
use std::io::{self, ErrorKind};
use tokio_util::io::ReaderStream;

pub async fn list_tracks(State(pool): State<PgPool>) -> ApiResult<Json<Vec<TrackListItem>>> {
    Ok(Json(music_repository::list_tracks(&pool).await?))
}

pub async fn track_audio(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Response> {
    let path = music_repository::track_file_path(&pool, entity_id)
        .await?
        .ok_or(ApiError::NotFound)?;
    let filename = path
        .strip_prefix("music/")
        .filter(|name| file_storage::valid_name(name) && name.ends_with(".m4a"))
        .ok_or(ApiError::NotFound)?;
    let filename = filename.to_owned();
    let (file, size) = tokio::task::spawn_blocking(move || -> io::Result<_> {
        let root = file_storage::open_app_data()?;
        let music = file_storage::open_directory(&root, "music")?;
        let file = file_storage::open_file(&music, &filename)?;
        let size = file.metadata()?.len();
        Ok((file.into_std(), size))
    })
    .await
    .map_err(ApiError::internal)?
    .map_err(|error| match error.kind() {
        ErrorKind::NotFound => ApiError::NotFound,
        ErrorKind::PermissionDenied => ApiError::Forbidden,
        _ => ApiError::internal(error),
    })?;

    Ok(Response::builder()
        .header(header::CONTENT_TYPE, "audio/mp4")
        .header(header::CONTENT_LENGTH, size)
        .body(Body::from_stream(ReaderStream::new(
            tokio::fs::File::from_std(file),
        )))
        .map_err(ApiError::internal)?)
}

pub async fn import_track(
    State(pool): State<PgPool>,
    Json(payload): Json<ImportTrackRequest>,
) -> ApiResult<(StatusCode, Json<Track>)> {
    let track = music_service::import_track(&pool, &payload.url).await?;
    Ok((StatusCode::CREATED, Json(track)))
}
