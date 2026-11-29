use crate::api::error::{ApiError, ApiResult};
use crate::models::literary_entry::{SaveLiteraryCategory, SaveLiteraryEntry};
use crate::repositories::literary_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::Value;
use sqlx::PgPool;

pub async fn get_collection(State(pool): State<PgPool>) -> ApiResult<Json<Value>> {
    Ok(Json(literary_repository::get_collection(&pool).await?))
}

fn validate_entry(entry: &SaveLiteraryEntry) -> ApiResult<()> {
    if entry.content.trim().is_empty()
        || !matches!(entry.kind.as_str(), "quote" | "poem")
        || (entry.kind == "quote" && entry.title.is_some())
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

pub async fn create_entry(
    State(pool): State<PgPool>,
    Json(entry): Json<SaveLiteraryEntry>,
) -> ApiResult<StatusCode> {
    validate_entry(&entry)?;
    literary_repository::save_entry(&pool, None, &entry).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(entry): Json<SaveLiteraryEntry>,
) -> ApiResult<StatusCode> {
    validate_entry(&entry)?;
    if !literary_repository::save_entry(&pool, Some(id), &entry).await? {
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
