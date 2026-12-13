use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::Value;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::decision::{
    DecisionAlternative, DecisionDraft, DecisionForecast, DecisionRetrospective,
    DecisionStatusChange, DecisionTimelineEntry, DecisionTitle, ForecastEvaluation,
};
use crate::repositories::decision_repository as repository;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Value>>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn details(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Json<Value>> {
    Ok(Json(repository::details(&pool, id).await?))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(input): Json<DecisionTitle>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let title = input.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    let id = repository::create(&pool, title).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

fn valid_percent(value: Option<i32>) -> bool {
    value.is_none_or(|value| (0..=100).contains(&value))
}

async fn save_draft(
    pool: &PgPool,
    id: i32,
    draft: DecisionDraft,
    record: bool,
) -> ApiResult<StatusCode> {
    if draft.title.trim().is_empty()
        || !valid_percent(draft.confidence)
        || (!record && draft.status.requires_recorded_decision())
    {
        return Err(ApiError::BadRequest);
    }
    repository::save_draft(pool, id, draft, record).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(draft): Json<DecisionDraft>,
) -> ApiResult<StatusCode> {
    save_draft(&pool, id, draft, false).await
}

pub async fn record(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(draft): Json<DecisionDraft>,
) -> ApiResult<StatusCode> {
    save_draft(&pool, id, draft, true).await
}

pub async fn set_status(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(change): Json<DecisionStatusChange>,
) -> ApiResult<StatusCode> {
    repository::set_status(&pool, id, change.status).await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn save_alternative(
    pool: &PgPool,
    decision_id: i32,
    id: Option<i32>,
    alternative: DecisionAlternative,
) -> ApiResult<StatusCode> {
    if alternative.name.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    repository::save_alternative(pool, decision_id, id, alternative).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn add_alternative(
    State(pool): State<PgPool>,
    Path(decision_id): Path<i32>,
    Json(alternative): Json<DecisionAlternative>,
) -> ApiResult<StatusCode> {
    save_alternative(&pool, decision_id, None, alternative).await
}

pub async fn update_alternative(
    State(pool): State<PgPool>,
    Path((decision_id, id)): Path<(i32, i32)>,
    Json(alternative): Json<DecisionAlternative>,
) -> ApiResult<StatusCode> {
    save_alternative(&pool, decision_id, Some(id), alternative).await
}

pub async fn delete_alternative(
    State(pool): State<PgPool>,
    Path((decision_id, id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    repository::delete_alternative(&pool, decision_id, id).await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn save_forecast(
    pool: &PgPool,
    decision_id: i32,
    id: Option<i32>,
    forecast: DecisionForecast,
) -> ApiResult<StatusCode> {
    if forecast.expected_development.trim().is_empty() || !valid_percent(forecast.probability) {
        return Err(ApiError::BadRequest);
    }
    repository::save_forecast(pool, decision_id, id, forecast).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn add_forecast(
    State(pool): State<PgPool>,
    Path(decision_id): Path<i32>,
    Json(forecast): Json<DecisionForecast>,
) -> ApiResult<StatusCode> {
    save_forecast(&pool, decision_id, None, forecast).await
}

pub async fn update_forecast(
    State(pool): State<PgPool>,
    Path((decision_id, id)): Path<(i32, i32)>,
    Json(forecast): Json<DecisionForecast>,
) -> ApiResult<StatusCode> {
    save_forecast(&pool, decision_id, Some(id), forecast).await
}

pub async fn delete_forecast(
    State(pool): State<PgPool>,
    Path((decision_id, id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    repository::delete_forecast(&pool, decision_id, id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn evaluate_forecast(
    State(pool): State<PgPool>,
    Path((decision_id, id)): Path<(i32, i32)>,
    Json(evaluation): Json<ForecastEvaluation>,
) -> ApiResult<StatusCode> {
    if [&evaluation.actual_development, &evaluation.assessment]
        .into_iter()
        .all(|text| text.as_deref().is_none_or(|text| text.trim().is_empty()))
    {
        return Err(ApiError::BadRequest);
    }
    repository::evaluate_forecast(&pool, decision_id, id, evaluation).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn add_timeline_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(entry): Json<DecisionTimelineEntry>,
) -> ApiResult<StatusCode> {
    if entry.content.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    repository::add_timeline_entry(&pool, id, entry).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn add_retrospective(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(review): Json<DecisionRetrospective>,
) -> ApiResult<StatusCode> {
    repository::add_retrospective(&pool, id, review).await?;
    Ok(StatusCode::NO_CONTENT)
}
