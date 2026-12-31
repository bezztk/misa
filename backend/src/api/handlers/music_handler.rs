use crate::api::error::{ApiError, ApiResult};
use crate::models::music::{
    CreateGenreRequest, Genre, GenreOption, GenreStatisticsRequest, ImportTrackRequest,
    PlaybackEvent, PlaybackIdKind, Rating, Track, TrackEditDetails, TrackListItem,
    UpdateTrackRequest,
};
use crate::repositories::music_repository::TrackUpdate;
use crate::repositories::{music_repository, playback_repository};
use crate::services::{file_storage, music_service, tag_service};
use axum::{
    Json,
    body::Body,
    extract::{Multipart, Path, State},
    http::{HeaderMap, StatusCode, header},
    response::Response,
};
use serde_json::{Value, json};
use sqlx::PgPool;
use std::io::{self, ErrorKind};
use tokio_util::io::ReaderStream;

pub async fn list_tracks(State(pool): State<PgPool>) -> ApiResult<Json<Vec<TrackListItem>>> {
    let mut tracks = music_repository::list_tracks(&pool).await?;
    let appearances = tracks
        .iter_mut()
        .flat_map(|track| &mut track.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(tracks))
}

pub async fn log_playback(
    State(pool): State<PgPool>,
    Path(session_id): Path<i32>,
    Json(event): Json<PlaybackEvent>,
) -> ApiResult<StatusCode> {
    match playback_repository::apply_event(&pool, session_id, event).await {
        Ok(true) => Ok(StatusCode::NO_CONTENT),
        Ok(false) => Err(ApiError::Conflict),
        Err(sqlx::Error::RowNotFound) => Err(ApiError::NotFound),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::NotFound)
        }
        Err(sqlx::Error::Database(error)) if error.is_check_violation() => {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn reserve_playback_id(
    State(pool): State<PgPool>,
    Path(kind): Path<PlaybackIdKind>,
) -> ApiResult<Json<Value>> {
    let id = playback_repository::reserve_id(&pool, kind).await?;
    Ok(Json(json!({ "id": id })))
}

pub async fn list_ratings(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Rating>>> {
    Ok(Json(music_repository::list_ratings(&pool).await?))
}

pub async fn list_assignable_genres(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Genre>>> {
    Ok(Json(music_repository::list_assignable_genres(&pool).await?))
}

pub async fn list_genre_parents(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Genre>>> {
    Ok(Json(music_repository::list_genre_parents(&pool).await?))
}

pub async fn create_genre(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateGenreRequest>,
) -> ApiResult<StatusCode> {
    let name = payload.name.trim();
    if name.is_empty() || !music_repository::create_genre(&pool, name, payload.parent_id).await? {
        return Err(ApiError::BadRequest);
    }
    Ok(StatusCode::CREATED)
}

pub async fn get_track(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<TrackEditDetails>> {
    let details = music_repository::track_edit_details(&pool, entity_id)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok(Json(details))
}

pub async fn genre_statistics(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(selection): Json<GenreStatisticsRequest>,
) -> ApiResult<Json<Vec<GenreOption>>> {
    Ok(Json(
        music_repository::genre_options(&pool, entity_id, &selection.genre_ids).await?,
    ))
}

pub async fn update_track(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(fields): Json<UpdateTrackRequest>,
) -> ApiResult<StatusCode> {
    if fields.title.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    match music_repository::update_track(&pool, entity_id, &fields).await {
        Ok(TrackUpdate::Updated) => Ok(StatusCode::NO_CONTENT),
        Ok(TrackUpdate::NotFound) => Err(ApiError::NotFound),
        Ok(TrackUpdate::InvalidGenres) => Err(ApiError::BadRequest),
        Err(sqlx::Error::Database(error))
            if error.is_foreign_key_violation() || error.is_check_violation() =>
        {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn delete_track(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<StatusCode> {
    music_service::delete_track(&pool, entity_id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn track_audio(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Response> {
    let path = music_repository::track_file_path(&pool, entity_id)
        .await?
        .ok_or(ApiError::NotFound)?;
    let filename = music_service::track_filename(&path).ok_or(ApiError::NotFound)?;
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
    let track =
        music_service::import_track(&pool, &payload.url, payload.use_firefox_cookies).await?;
    Ok((StatusCode::CREATED, Json(track)))
}

pub async fn import_local_track(
    State(pool): State<PgPool>,
    headers: HeaderMap,
    multipart: Multipart,
) -> ApiResult<(StatusCode, Json<Track>)> {
    if headers
        .get("x-resona-import")
        .is_none_or(|value| value != "1")
    {
        return Err(ApiError::Forbidden);
    }
    let track = music_service::import_local_track(&pool, multipart).await?;
    Ok((StatusCode::CREATED, Json(track)))
}
