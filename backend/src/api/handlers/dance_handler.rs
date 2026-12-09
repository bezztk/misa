use crate::api::error::{ApiError, ApiResult};
use crate::models::dance::{DanceCard, DanceDetails, DanceGenre};
use crate::repositories::dance_repository;
use axum::Json;
use axum::extract::{Path, Query, State};
use serde::Deserialize;
use sqlx::PgPool;

#[derive(Deserialize)]
pub struct CardFilter {
    genre_id: Option<i32>,
}

pub async fn genres(State(pool): State<PgPool>) -> ApiResult<Json<Vec<DanceGenre>>> {
    Ok(Json(dance_repository::genres(&pool).await?))
}

pub async fn cards(
    State(pool): State<PgPool>,
    Query(filter): Query<CardFilter>,
) -> ApiResult<Json<Vec<DanceCard>>> {
    Ok(Json(dance_repository::cards(&pool, filter.genre_id).await?))
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<DanceDetails>> {
    dance_repository::details(&pool, id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}
