use crate::api::error::{ApiError, ApiResult};
use crate::models::dance::{DanceCard, DanceDetails, DanceFields, DanceGenre, DanceMasteryLevel};
use crate::repositories::dance_repository;
use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use serde::Deserialize;
use sqlx::PgPool;

#[derive(Deserialize)]
pub struct CardFilter {
    genre_id: Option<i32>,
}

pub async fn genres(State(pool): State<PgPool>) -> ApiResult<Json<Vec<DanceGenre>>> {
    Ok(Json(dance_repository::genres(&pool).await?))
}

pub async fn mastery_levels(State(pool): State<PgPool>) -> ApiResult<Json<Vec<DanceMasteryLevel>>> {
    Ok(Json(dance_repository::mastery_levels(&pool).await?))
}

pub async fn cards(
    State(pool): State<PgPool>,
    Query(filter): Query<CardFilter>,
) -> ApiResult<Json<Vec<DanceCard>>> {
    Ok(Json(dance_repository::cards(&pool, filter.genre_id).await?))
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<DanceDetails>> {
    dance_repository::details(&pool, entity_id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(fields): Json<DanceFields>,
) -> ApiResult<StatusCode> {
    match dance_repository::update(&pool, entity_id, &fields).await {
        Ok(true) => Ok(StatusCode::NO_CONTENT),
        Ok(false) => Err(ApiError::NotFound),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}
