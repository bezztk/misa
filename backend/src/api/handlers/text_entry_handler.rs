use crate::api::error::{ApiError, ApiResult};
use crate::models::text_entry::{
    CreateTextEntry, SaveTextCategory, SaveTextEntry, TextCategory, TextCollection, TextEntry,
};
use crate::repositories::text_entry_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;
use uuid::Uuid;

pub async fn get_collection(State(pool): State<PgPool>) -> ApiResult<Json<TextCollection>> {
    let entries = text_entry_repository::get_entries(&pool, None, None).await?;
    let categories = text_entry_repository::get_categories(&pool).await?;
    Ok(Json(TextCollection {
        entries,
        categories,
    }))
}

pub async fn get_chapter_entries(
    State(pool): State<PgPool>,
    Path((book_id, chapter_index)): Path<(Uuid, i32)>,
) -> ApiResult<Json<Vec<TextEntry>>> {
    if chapter_index < 0 {
        return Err(ApiError::BadRequest);
    }
    Ok(Json(
        text_entry_repository::get_entries(&pool, Some(book_id), Some(chapter_index)).await?,
    ))
}

pub async fn get_categories(State(pool): State<PgPool>) -> ApiResult<Json<Vec<TextCategory>>> {
    Ok(Json(text_entry_repository::get_categories(&pool).await?))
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
    Path(id): Path<i32>,
    Json(entry): Json<SaveTextEntry>,
) -> ApiResult<StatusCode> {
    if !entry.is_valid() {
        return Err(ApiError::BadRequest);
    }
    if !text_entry_repository::update_entry(&pool, id, &entry).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !text_entry_repository::delete_entry(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_category(
    State(pool): State<PgPool>,
    Json(category): Json<SaveTextCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    text_entry_repository::create_category(&pool, name).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(category): Json<SaveTextCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !text_entry_repository::update_category(&pool, id, name).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !text_entry_repository::delete_category(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
