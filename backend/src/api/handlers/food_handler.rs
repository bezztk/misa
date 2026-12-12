use axum::Json;
use axum::extract::{Query, State};
use serde::Deserialize;
use sqlx::PgPool;

use crate::api::error::ApiResult;
use crate::models::food::FoodSummary;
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
