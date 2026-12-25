use crate::api::error::{ApiError, ApiResult};
use crate::models::book::{Book, BookProgress, BookUpdate, CreateBook};
use crate::repositories::book_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Book>>> {
    Ok(Json(book_repository::list(&pool).await?))
}

pub async fn get(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Json<Book>> {
    let book = book_repository::get(&pool, id)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok(Json(book))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(book): Json<CreateBook>,
) -> ApiResult<StatusCode> {
    if !book.metadata.is_valid() || book.directory_id <= 0 || book.word_count < 0 {
        return Err(ApiError::BadRequest);
    }
    book_repository::create(&pool, &book).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(update): Json<BookUpdate>,
) -> ApiResult<StatusCode> {
    if matches!(&update, BookUpdate::Metadata(metadata) if !metadata.is_valid()) {
        return Err(ApiError::BadRequest);
    }
    if !book_repository::update(&pool, id, update).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_progress(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(progress): Json<BookProgress>,
) -> ApiResult<StatusCode> {
    if matches!(&progress, BookProgress::Bookmark { chapter_index, progress_words, word_count }
        if *chapter_index < 0 || !(0..=*word_count).contains(progress_words))
    {
        return Err(ApiError::BadRequest);
    }
    if !book_repository::update_progress(&pool, id, progress).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !book_repository::delete(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
