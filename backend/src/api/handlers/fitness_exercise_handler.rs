use axum::Json;
use axum::extract::{Path, State};
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::fitness_exercise::{FitnessCatalog, FitnessExerciseDetails};
use crate::repositories::fitness_exercise_repository;

pub async fn catalog(State(pool): State<PgPool>) -> ApiResult<Json<FitnessCatalog>> {
    Ok(Json(fitness_exercise_repository::catalog(&pool).await?))
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<FitnessExerciseDetails>> {
    fitness_exercise_repository::details(&pool, entity_id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}
