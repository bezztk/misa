use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::{EntityFieldVersion, EntityRatings, EntityRatingsUpdate};
use crate::repositories::entity_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_ratings(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<EntityRatings>> {
    entity_repository::get_ratings(&pool, entity_id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn update_ratings(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(payload): Json<EntityRatingsUpdate>,
) -> ApiResult<StatusCode> {
    if payload.importance_id.is_none() && payload.urgency_id.is_none() {
        return Err(ApiError::BadRequest);
    }
    match entity_repository::update_ratings(&pool, entity_id, &payload).await {
        Ok(true) => Ok(StatusCode::NO_CONTENT),
        Ok(false) => Err(ApiError::NotFound),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn get_field_versions(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<Vec<EntityFieldVersion>>> {
    Ok(Json(
        entity_repository::get_field_versions(&pool, entity_id).await?,
    ))
}
