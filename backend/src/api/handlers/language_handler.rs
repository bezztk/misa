use crate::api::error::{ApiError, ApiResult};
use crate::models::language::{Meaning, MeaningInput, WordInput};
use crate::repositories::language_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_meanings(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Meaning>>> {
    Ok(Json(language_repository::get_meanings(&pool).await?))
}

pub async fn create_meaning(
    State(pool): State<PgPool>,
    Json(meaning): Json<MeaningInput>,
) -> ApiResult<StatusCode> {
    let title = meaning.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    language_repository::create_meaning(&pool, title).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_meaning(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(meaning): Json<MeaningInput>,
) -> ApiResult<StatusCode> {
    let title = meaning.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    change_status(language_repository::update_meaning(&pool, id, title).await?)
}

pub async fn delete_meaning(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    change_status(language_repository::delete_meaning(&pool, id).await?)
}

pub async fn create_word(
    State(pool): State<PgPool>,
    Path(meaning_id): Path<i32>,
    Json(word): Json<WordInput>,
) -> ApiResult<StatusCode> {
    validate_word(&word)?;
    match language_repository::create_word(&pool, meaning_id, &word).await {
        Ok(true) => Ok(StatusCode::CREATED),
        Ok(false) => Err(ApiError::BadRequest),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::NotFound)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn update_word(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(word): Json<WordInput>,
) -> ApiResult<StatusCode> {
    validate_word(&word)?;
    change_status(language_repository::update_word(&pool, id, &word).await?)
}

pub async fn delete_word(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    change_status(language_repository::delete_word(&pool, id).await?)
}

fn validate_word(word: &WordInput) -> ApiResult<()> {
    if word.term.trim().is_empty() || !matches!(word.language_code.as_str(), "de" | "en" | "tr") {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

fn change_status(changed: bool) -> ApiResult<StatusCode> {
    if changed {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::NotFound)
    }
}
