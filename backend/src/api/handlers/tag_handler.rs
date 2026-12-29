use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::tag::{SaveTagRequest, TagCatalog};
use crate::repositories::tag_repository as repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<TagCatalog>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveTagRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let name = payload.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }

    let id = repository::create(&pool, name, &payload.entity_type_ids)
        .await
        .map_err(save_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveTagRequest>,
) -> ApiResult<StatusCode> {
    let name = payload.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }

    if !repository::update(&pool, id, name, &payload.entity_type_ids)
        .await
        .map_err(save_error)?
    {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

fn save_error(error: sqlx::Error) -> ApiError {
    match error {
        sqlx::Error::Database(error) if error.is_foreign_key_violation() => ApiError::BadRequest,
        error => error.into(),
    }
}
