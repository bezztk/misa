use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::Value;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::self_image::{ArchiveUpdate, EntryFields, TraitStatusUpdate};
use crate::repositories::self_image_repository as repository;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Value>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(fields): Json<EntryFields>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate(&fields)?;
    let id = repository::create(&pool, &fields).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(fields): Json<EntryFields>,
) -> ApiResult<StatusCode> {
    validate(&fields)?;
    repository::update(&pool, id, &fields).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn set_archived(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(update): Json<ArchiveUpdate>,
) -> ApiResult<StatusCode> {
    repository::set_archived(&pool, id, update.archived).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn set_trait_status(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(update): Json<TraitStatusUpdate>,
) -> ApiResult<StatusCode> {
    repository::set_trait_status(&pool, id, &update.status).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    repository::delete(&pool, id).await?;
    Ok(StatusCode::NO_CONTENT)
}

fn validate(fields: &EntryFields) -> ApiResult<()> {
    if fields.primary_text().trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}
