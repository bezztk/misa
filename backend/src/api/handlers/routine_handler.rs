use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::routine::CreateRoutineRequest;
use crate::repositories::routine_repository;
use crate::services::routine_execution_service;
use crate::validation::valid_name;
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;
use serde::Serialize;
use sqlx::PgPool;

#[derive(Serialize)]
pub struct GenerateExecutionsResponse {
    pub generated: usize,
}

pub async fn create_routine(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateRoutineRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if !valid_name(&payload.name, 150)
        || !routine_execution_service::valid_recurrence_rule(&payload.recurrence_rule)
        || payload.estimated_duration_minutes <= 0
        || payload.max_occurrences.is_some_and(|count| count <= 0)
        || payload
            .end_on
            .is_some_and(|end| end < payload.start_at.date())
    {
        return Err(ApiError::BadRequest);
    }

    let id = routine_repository::create_routine(&pool, &payload).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn generate_executions(
    State(pool): State<PgPool>,
) -> ApiResult<Json<GenerateExecutionsResponse>> {
    Ok(Json(GenerateExecutionsResponse {
        generated: routine_execution_service::generate_executions(&pool).await?,
    }))
}
