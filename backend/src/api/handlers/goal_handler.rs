use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::goal::{GoalCompletionRequest, SaveGoalRequest};
use crate::repositories::goal_repository;
use crate::validation::valid_name;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn create_goal(
    State(pool): State<PgPool>,
    Path(context_id): Path<i32>,
    Json(payload): Json<SaveGoalRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if !valid_name(&payload.name, 150) {
        return Err(ApiError::BadRequest);
    }
    let id = goal_repository::create_goal(&pool, context_id, &payload)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_goal(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveGoalRequest>,
) -> ApiResult<StatusCode> {
    if !valid_name(&payload.name, 150) {
        return Err(ApiError::BadRequest);
    }
    if !goal_repository::update_goal(&pool, id, &payload).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn set_goal_completion(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<GoalCompletionRequest>,
) -> ApiResult<StatusCode> {
    if !goal_repository::set_goal_completion(&pool, id, payload.completed).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn link_entity(
    State(pool): State<PgPool>,
    Path((goal_id, entity_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    if !goal_repository::link_entity(&pool, goal_id, entity_id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn unlink_entity(
    State(pool): State<PgPool>,
    Path((goal_id, entity_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    goal_repository::unlink_entity(&pool, goal_id, entity_id).await?;
    Ok(StatusCode::NO_CONTENT)
}
