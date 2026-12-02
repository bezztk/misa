use crate::api::error::ApiResult;
use crate::models::music::{ImportTrackRequest, Track};
use crate::services::music_service;
use axum::{Json, extract::State, http::StatusCode};
use sqlx::PgPool;

pub async fn import_track(
    State(pool): State<PgPool>,
    Json(payload): Json<ImportTrackRequest>,
) -> ApiResult<(StatusCode, Json<Track>)> {
    let track = music_service::import_track(&pool, &payload.url).await?;
    Ok((StatusCode::CREATED, Json(track)))
}
