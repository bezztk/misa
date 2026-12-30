use crate::api::error::{ApiError, ApiResult};
use crate::models::journal::{
    CreateJournalEntry, CreateJournalRelation, JournalMonth, JournalMonthQuery, JournalRelation,
    JournalRelationTarget, JournalVariant, UpdateJournalEntry,
};
use crate::models::media_asset::IconAppearance;
use crate::repositories::journal_repository;
use crate::services::media_asset_service::{
    icon_assignment_error, read_icon, validate_icon_appearance,
};
use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_journal(
    State(pool): State<PgPool>,
    Query(query): Query<JournalMonthQuery>,
) -> ApiResult<Json<JournalMonth>> {
    let entries = journal_repository::get_month_entries(&pool, query.month).await?;
    let mut prompts = journal_repository::get_prompts(&pool).await?;
    for prompt in &mut prompts {
        prompt.icon = read_icon(&pool, prompt.icon_id).await?;
    }
    Ok(Json(JournalMonth { prompts, entries }))
}

pub async fn update_prompt_appearance(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(appearance): Json<IconAppearance>,
) -> ApiResult<StatusCode> {
    validate_icon_appearance(&pool, &appearance).await?;
    if !journal_repository::update_prompt_icon(&pool, id, &appearance)
        .await
        .map_err(icon_assignment_error)?
    {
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

pub async fn update_entry_variant(
    State(pool): State<PgPool>,
    Path((id, variant)): Path<(i32, JournalVariant)>,
    Json(entry): Json<UpdateJournalEntry>,
) -> ApiResult<StatusCode> {
    if entry.content.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !journal_repository::set_entry_variant(&pool, id, variant, Some(&entry.content)).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_entry_variant(
    State(pool): State<PgPool>,
    Path((id, variant)): Path<(i32, JournalVariant)>,
) -> ApiResult<StatusCode> {
    if !journal_repository::set_entry_variant(&pool, id, variant, None).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn get_entry_relations(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<JournalRelation>>> {
    Ok(Json(
        journal_repository::get_entry_relations(&pool, &[id]).await?,
    ))
}

pub async fn get_relation_targets(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<JournalRelationTarget>>> {
    Ok(Json(
        journal_repository::get_additional_relation_targets(&pool).await?,
    ))
}

pub async fn create_entry_relation(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(target): Json<CreateJournalRelation>,
) -> ApiResult<StatusCode> {
    match journal_repository::create_entry_relation(&pool, id, target).await? {
        Some(true) => Ok(StatusCode::CREATED),
        Some(false) => Err(ApiError::Conflict),
        None => Err(ApiError::NotFound),
    }
}

pub async fn delete_entry_relation(
    State(pool): State<PgPool>,
    Path((id, relation_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    if !journal_repository::delete_entry_relation(&pool, id, relation_id).await? {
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
