use axum::Json;
use axum::extract::{Path, Query, State};
use serde::Deserialize;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::food::{FoodDetails, FoodSummary};
use crate::repositories::bls_repository;

#[derive(Deserialize)]
pub struct FoodQuery {
    query: Option<String>,
}

pub async fn list(
    State(pool): State<PgPool>,
    Query(params): Query<FoodQuery>,
) -> ApiResult<Json<Vec<FoodSummary>>> {
    let query = params
        .query
        .as_deref()
        .map(str::trim)
        .filter(|query| !query.is_empty());
    Ok(Json(bls_repository::list_foods(&pool, query).await?))
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<FoodDetails>> {
    bls_repository::food_details(&pool, id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}
