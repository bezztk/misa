use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::Value;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::experiment::{ExperimentEvaluation, ExperimentPlan, ExperimentUpdate};
use crate::repositories::experiment_repository as repository;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Value>>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn details(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Json<Value>> {
    Ok(Json(repository::details(&pool, id).await?))
}

fn validate_plan(plan: &ExperimentPlan) -> ApiResult<()> {
    if plan.title.trim().is_empty() || plan.start_date > plan.end_date {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(plan): Json<ExperimentPlan>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate_plan(&plan)?;
    let id = repository::create(&pool, plan).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(update): Json<ExperimentUpdate>,
) -> ApiResult<StatusCode> {
    validate_plan(&update.plan)?;
    repository::update(&pool, id, update).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !repository::delete(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_evaluation(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(evaluation): Json<ExperimentEvaluation>,
) -> ApiResult<StatusCode> {
    repository::evaluate(&pool, id, evaluation).await?;
    Ok(StatusCode::NO_CONTENT)
}
