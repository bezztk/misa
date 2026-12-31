use crate::api::error::{ApiError, ApiResult};
use crate::models::text_entry::{CreateTextEntry, SaveTextEntry, TextEntry};
use crate::repositories::text_entry_repository;
use crate::services::tag_service;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_collection(State(pool): State<PgPool>) -> ApiResult<Json<Vec<TextEntry>>> {
    let mut entries = text_entry_repository::get_entries(&pool, None, None).await?;
    let appearances = entries
        .iter_mut()
        .flat_map(|entry| &mut entry.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(entries))
}

pub async fn get_chapter_entries(
    State(pool): State<PgPool>,
    Path((book_id, chapter_index)): Path<(i32, i32)>,
) -> ApiResult<Json<Vec<TextEntry>>> {
    if chapter_index < 0 {
        return Err(ApiError::BadRequest);
    }
    let mut entries =
        text_entry_repository::get_entries(&pool, Some(book_id), Some(chapter_index)).await?;
    let appearances = entries
        .iter_mut()
        .flat_map(|entry| &mut entry.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(entries))
}

pub async fn create_entry(
    State(pool): State<PgPool>,
    Json(entry): Json<CreateTextEntry>,
) -> ApiResult<StatusCode> {
    if !entry.is_valid() {
        return Err(ApiError::BadRequest);
    }
    if !text_entry_repository::create_entry(&pool, &entry).await? {
        return Err(ApiError::Conflict);
    }
    Ok(StatusCode::CREATED)
}

pub async fn update_entry(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(entry): Json<SaveTextEntry>,
) -> ApiResult<StatusCode> {
    if !entry.is_valid() {
        return Err(ApiError::BadRequest);
    }
    if !text_entry_repository::update_entry(&pool, entity_id, &entry).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_entry(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !text_entry_repository::delete_entry(&pool, entity_id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
