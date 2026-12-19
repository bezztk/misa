use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::body_measurement::{BodyMeasurement, BodyMeasurementFields};
use crate::repositories::body_measurement_repository as repository;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<BodyMeasurement>>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(fields): Json<BodyMeasurementFields>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if !fields.valid() {
        return Err(ApiError::BadRequest);
    }
    let id = repository::save(&pool, None, &fields)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(fields): Json<BodyMeasurementFields>,
) -> ApiResult<StatusCode> {
    if !fields.valid() {
        return Err(ApiError::BadRequest);
    }
    repository::save(&pool, Some(id), &fields)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !repository::delete(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
