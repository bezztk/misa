use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::routine::{
    CreateRoutineRequest, RoutineListItem, ScheduleRoutineExecutionRequest, SystemRoutineType,
};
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

pub async fn get_routines(State(pool): State<PgPool>) -> ApiResult<Json<Vec<RoutineListItem>>> {
    Ok(Json(routine_repository::get_routines(&pool).await?))
}

pub async fn create_routine(
    State(pool): State<PgPool>,
    Json(mut payload): Json<CreateRoutineRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let name = validate_settings(&pool, &mut payload).await?;
    let id = routine_execution_service::save_routine(&pool, None, &payload, &name).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_routine(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(mut payload): Json<CreateRoutineRequest>,
) -> ApiResult<StatusCode> {
    let name = validate_settings(&pool, &mut payload).await?;
    routine_execution_service::save_routine(&pool, Some(id), &payload, &name).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn schedule_execution(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<ScheduleRoutineExecutionRequest>,
) -> ApiResult<StatusCode> {
    routine_repository::schedule_execution(&pool, id, payload.scheduled_at).await?;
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

async fn validate_settings(pool: &PgPool, payload: &mut CreateRoutineRequest) -> ApiResult<String> {
    let flexible = payload.flexible_period.is_some();
    let policy = payload
        .expiration_policy
        .get_or_insert_with(|| if flexible { "OnWindowEnd" } else { "Never" }.to_owned());
    let valid_schedule = match payload.flexible_period.as_deref() {
        Some("Daily" | "Weekly" | "Monthly") => {
            payload.recurrence_rule.is_none()
                && payload.max_occurrences.is_none()
                && payload
                    .occurrences_per_period
                    .is_some_and(|count| count > 0)
                && payload
                    .estimated_duration_minutes
                    .is_some_and(|duration| duration > 0)
        }
        None => {
            payload.occurrences_per_period.is_none()
                && payload
                    .recurrence_rule
                    .as_deref()
                    .is_some_and(routine_execution_service::valid_recurrence_rule)
        }
        _ => false,
    };
    if !valid_schedule
        || !matches!(
            policy.as_str(),
            "OnNextOccurrence" | "OnWindowEnd" | "Never"
        )
        || payload
            .estimated_duration_minutes
            .is_some_and(|minutes| minutes <= 0)
        || payload.max_occurrences.is_some_and(|count| count <= 0)
        || payload
            .end_on
            .is_some_and(|end| end < payload.start_at.date())
    {
        return Err(ApiError::BadRequest);
    }

    let workout = payload.system_routine_type_key.as_deref() == Some("workout");
    if workout != payload.workout_plan_id.is_some() {
        return Err(ApiError::BadRequest);
    }
    if workout {
        return requested_name(payload).map(str::to_owned);
    }
    if let Some(key) = &payload.system_routine_type_key {
        routine_repository::get_system_routine_name(pool, key)
            .await?
            .ok_or(ApiError::BadRequest)
    } else {
        requested_name(payload).map(str::to_owned)
    }
}

fn requested_name(payload: &CreateRoutineRequest) -> ApiResult<&str> {
    payload
        .name
        .as_deref()
        .filter(|name| valid_name(name, 150))
        .map(str::trim)
        .ok_or(ApiError::BadRequest)
}
