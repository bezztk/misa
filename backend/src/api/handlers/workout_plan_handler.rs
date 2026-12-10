use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::workout_plan::{
    SaveWorkoutPlanRequest, UpdateWorkoutPlanExercise, WorkoutPlan, WorkoutPlanExercise,
    WorkoutPlanFilter,
};
use crate::repositories::workout_plan_repository as repository;
use crate::validation::valid_name;

pub async fn list(
    State(pool): State<PgPool>,
    Query(filter): Query<WorkoutPlanFilter>,
) -> ApiResult<Json<Vec<WorkoutPlan>>> {
    Ok(Json(
        repository::list(&pool, filter.exclude_exercise_id).await?,
    ))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveWorkoutPlanRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let name = payload.name.trim();
    if !valid_name(name, 150) {
        return Err(ApiError::BadRequest);
    }
    let id = repository::create(&pool, name).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn rename(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveWorkoutPlanRequest>,
) -> ApiResult<StatusCode> {
    let name = payload.name.trim();
    if !valid_name(name, 150) {
        return Err(ApiError::BadRequest);
    }
    if !repository::rename(&pool, id, name).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    repository::delete(&pool, id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn exercises(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<WorkoutPlanExercise>>> {
    Ok(Json(repository::exercises(&pool, id).await?))
}

pub async fn add_exercise(
    State(pool): State<PgPool>,
    Path((id, exercise_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    repository::add_exercise(&pool, id, exercise_id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_exercise(
    State(pool): State<PgPool>,
    Path((id, exercise_id)): Path<(i32, i32)>,
    Json(payload): Json<UpdateWorkoutPlanExercise>,
) -> ApiResult<StatusCode> {
    if payload.prescription.trim().chars().count() > 150
        || payload
            .weight_kg
            .is_some_and(|weight| !(0.0..=99_999_999.99).contains(&weight))
    {
        return Err(ApiError::BadRequest);
    }
    repository::update_exercise(&pool, id, exercise_id, &payload).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn remove_exercise(
    State(pool): State<PgPool>,
    Path((id, exercise_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    repository::remove_exercise(&pool, id, exercise_id).await?;
    Ok(StatusCode::NO_CONTENT)
}
