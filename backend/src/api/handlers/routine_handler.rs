use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::routine::{Routine, SaveRoutineRequest, SystemRoutineType};
use crate::repositories::routine_repository;
use crate::services::routine_execution_service;
use crate::validation::valid_name;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde::Serialize;
use sqlx::PgPool;

#[derive(Serialize)]
pub struct GenerateExecutionsResponse {
    pub generated: usize,
}

pub async fn get_routines(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Routine>>> {
    Ok(Json(routine_repository::get_routines(&pool).await?))
}

pub async fn create_routine(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveRoutineRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate_schedule(&payload)?;
    let name = if let Some(key) = &payload.system_routine_type_key {
        routine_repository::get_system_routine_name(&pool, key)
            .await?
            .ok_or(ApiError::BadRequest)?
    } else {
        requested_name(&payload)?.to_owned()
    };
    let id = routine_repository::create_routine(&pool, &payload, &name)
        .await?
        .ok_or(ApiError::Conflict)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_routine(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveRoutineRequest>,
) -> ApiResult<StatusCode> {
    validate_schedule(&payload)?;
    if !routine_execution_service::update_routine(&pool, id, &payload, requested_name(&payload)?)
        .await?
    {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_routine(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !routine_repository::delete_routine(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn get_system_routine_types(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<SystemRoutineType>>> {
    Ok(Json(
        routine_repository::get_system_routine_types(&pool).await?,
    ))
}

pub async fn generate_executions(
    State(pool): State<PgPool>,
) -> ApiResult<Json<GenerateExecutionsResponse>> {
    Ok(Json(GenerateExecutionsResponse {
        generated: routine_execution_service::generate_executions(&pool).await?,
    }))
}

fn validate_schedule(payload: &SaveRoutineRequest) -> ApiResult<()> {
    if !routine_execution_service::valid_recurrence_rule(&payload.recurrence_rule)
        || payload.estimated_duration_minutes <= 0
        || payload.max_occurrences.is_some_and(|count| count <= 0)
        || payload
            .end_on
            .is_some_and(|end| end < payload.start_at.date())
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

fn requested_name(payload: &SaveRoutineRequest) -> ApiResult<&str> {
    payload
        .name
        .as_deref()
        .filter(|name| valid_name(name, 150))
        .map(str::trim)
        .ok_or(ApiError::BadRequest)
}
