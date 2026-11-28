use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::routine::{
    CreateRoutineRequest, RoutineField, RoutineFieldUpdate, RoutineFieldUpdateRequest,
    RoutineListItem, SystemRoutineType,
};
use crate::repositories::routine_repository;
use crate::services::routine_execution_service;
use crate::validation::valid_name;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde::Serialize;
use serde::de::DeserializeOwned;
use serde_json::Value;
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
    Json(payload): Json<CreateRoutineRequest>,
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

pub async fn update_routine_field(
    State(pool): State<PgPool>,
    Path((id, field_id)): Path<(i32, i32)>,
    Json(payload): Json<RoutineFieldUpdateRequest>,
) -> ApiResult<StatusCode> {
    let field = RoutineField::try_from(field_id).map_err(|_| ApiError::BadRequest)?;
    let update = match field {
        RoutineField::Name => {
            let name: String = parse_value(payload.value)?;
            if !valid_name(&name, 150) {
                return Err(ApiError::BadRequest);
            }
            RoutineFieldUpdate::Name(name.trim().to_owned())
        }
        RoutineField::RecurrenceRule => {
            let rule: String = parse_value(payload.value)?;
            if !routine_execution_service::valid_recurrence_rule(&rule) {
                return Err(ApiError::BadRequest);
            }
            RoutineFieldUpdate::RecurrenceRule(rule)
        }
        RoutineField::StartAt => RoutineFieldUpdate::StartAt(parse_value(payload.value)?),
        RoutineField::EndOn => RoutineFieldUpdate::EndOn(parse_value(payload.value)?),
        RoutineField::MaxOccurrences => {
            let count: Option<i32> = parse_value(payload.value)?;
            if count.is_some_and(|count| count <= 0) {
                return Err(ApiError::BadRequest);
            }
            RoutineFieldUpdate::MaxOccurrences(count)
        }
        RoutineField::EstimatedDurationMinutes => {
            let duration: Option<i32> = parse_value(payload.value)?;
            if duration.is_some_and(|minutes| minutes <= 0) {
                return Err(ApiError::BadRequest);
            }
            RoutineFieldUpdate::EstimatedDurationMinutes(duration)
        }
    };
    routine_execution_service::update_routine_field(&pool, id, field, update).await?;
    Ok(StatusCode::NO_CONTENT)
}

fn parse_value<T: DeserializeOwned>(value: Value) -> ApiResult<T> {
    serde_json::from_value(value).map_err(|_| ApiError::BadRequest)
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

fn validate_schedule(payload: &CreateRoutineRequest) -> ApiResult<()> {
    if !routine_execution_service::valid_recurrence_rule(&payload.recurrence_rule)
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
    Ok(())
}

fn requested_name(payload: &CreateRoutineRequest) -> ApiResult<&str> {
    payload
        .name
        .as_deref()
        .filter(|name| valid_name(name, 150))
        .map(str::trim)
        .ok_or(ApiError::BadRequest)
}
