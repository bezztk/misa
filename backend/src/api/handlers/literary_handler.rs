use crate::api::error::{ApiError, ApiResult};
use crate::models::literary_entry::{LiteraryCategory, SaveLiteraryCategory, SaveLiteraryEntry};
use crate::repositories::literary_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::Value;
use sqlx::PgPool;

pub async fn get_collection(State(pool): State<PgPool>) -> ApiResult<Json<Value>> {
    Ok(Json(literary_repository::get_collection(&pool).await?))
}

pub async fn get_categories(State(pool): State<PgPool>) -> ApiResult<Json<Vec<LiteraryCategory>>> {
    Ok(Json(literary_repository::get_categories(&pool).await?))
}

pub async fn create_entry(
    State(pool): State<PgPool>,
    Json(entry): Json<SaveLiteraryEntry>,
) -> ApiResult<StatusCode> {
    if !entry.is_valid() {
        return Err(ApiError::BadRequest);
    }
    literary_repository::create_entry(&pool, &entry, None).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(entry): Json<SaveLiteraryEntry>,
) -> ApiResult<StatusCode> {
    if !entry.is_valid() {
        return Err(ApiError::BadRequest);
    }
    if !literary_repository::update_entry(&pool, id, &entry).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !literary_repository::delete_entry(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_category(
    State(pool): State<PgPool>,
    Json(category): Json<SaveLiteraryCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    literary_repository::create_category(&pool, name).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(category): Json<SaveLiteraryCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !literary_repository::update_category(&pool, id, name).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !literary_repository::delete_category(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
