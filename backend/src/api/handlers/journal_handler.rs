use crate::api::error::{ApiError, ApiResult};
use crate::models::journal::{
    CreateJournalEntry, CreateJournalPrompt, JournalDateQuery, JournalDay, JournalPrompts,
    UpdateJournalEntry, UpdateJournalPrompt,
};
use crate::repositories::journal_repository;
use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_journal(
    State(pool): State<PgPool>,
    Query(query): Query<JournalDateQuery>,
) -> ApiResult<Json<JournalDay>> {
    let entries = journal_repository::get_entries(&pool, query.date).await?;
    let prompts = journal_repository::get_prompts(&pool).await?;
    Ok(Json(JournalDay { prompts, entries }))
}

pub async fn get_prompts(State(pool): State<PgPool>) -> ApiResult<Json<JournalPrompts>> {
    Ok(Json(journal_repository::get_prompts(&pool).await?))
}

pub async fn create_prompt(
    State(pool): State<PgPool>,
    Json(prompt): Json<CreateJournalPrompt>,
) -> ApiResult<StatusCode> {
    let title = prompt.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    journal_repository::create_prompt(&pool, prompt.period_type_id, title)
        .await
        .map_err(invalid_reference)?;
    Ok(StatusCode::CREATED)
}

pub async fn update_prompt(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(prompt): Json<UpdateJournalPrompt>,
) -> ApiResult<StatusCode> {
    let title = prompt.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !journal_repository::update_prompt(&pool, id, title).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_entry(
    State(pool): State<PgPool>,
    Json(entry): Json<CreateJournalEntry>,
) -> ApiResult<StatusCode> {
    if entry.content.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    journal_repository::create_entry(&pool, &entry)
        .await
        .map_err(invalid_reference)?;
    Ok(StatusCode::CREATED)
}

pub async fn update_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(entry): Json<UpdateJournalEntry>,
) -> ApiResult<StatusCode> {
    if entry.content.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !journal_repository::update_entry(&pool, id, &entry.content).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_entry(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !journal_repository::delete_entry(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

fn invalid_reference(error: sqlx::Error) -> ApiError {
    if error
        .as_database_error()
        .is_some_and(|error| error.is_foreign_key_violation())
    {
        return ApiError::BadRequest;
    }
    error.into()
}
