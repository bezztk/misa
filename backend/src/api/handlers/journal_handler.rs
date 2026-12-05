use crate::api::error::{ApiError, ApiResult};
use crate::models::journal::{
    CreateJournalEntry, JournalDateQuery, JournalDateRangeQuery, JournalDay,
    JournalPromptAppearance, UpdateJournalEntry,
};
use crate::repositories::journal_repository;
use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use chrono::NaiveDate;
use sqlx::PgPool;

pub async fn get_journal(
    State(pool): State<PgPool>,
    Query(query): Query<JournalDateQuery>,
) -> ApiResult<Json<JournalDay>> {
    let entries = journal_repository::get_entries(&pool, query.date).await?;
    let prompts = journal_repository::get_prompts(&pool).await?;
    Ok(Json(JournalDay { prompts, entries }))
}

pub async fn update_prompt_appearance(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(appearance): Json<JournalPromptAppearance>,
) -> ApiResult<StatusCode> {
    if !appearance.has_valid_colors() {
        return Err(ApiError::BadRequest);
    }
    if !journal_repository::update_prompt_appearance(&pool, id, &appearance).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn get_entry_dates(
    State(pool): State<PgPool>,
    Query(query): Query<JournalDateRangeQuery>,
) -> ApiResult<Json<Vec<NaiveDate>>> {
    Ok(Json(
        journal_repository::get_entry_dates(&pool, query.from, query.to).await?,
    ))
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
        .map_err(create_entry_error)?;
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

fn create_entry_error(error: sqlx::Error) -> ApiError {
    if let Some(database_error) = error.as_database_error() {
        if database_error.is_unique_violation() {
            return ApiError::Conflict;
        }
        if database_error.is_foreign_key_violation() {
            return ApiError::BadRequest;
        }
    }
    error.into()
}
