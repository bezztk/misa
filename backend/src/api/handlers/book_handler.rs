use crate::api::error::{ApiError, ApiResult};
use crate::models::book::{Book, BookProgress, CreateBook};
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
    if book.title.trim().is_empty() || book.directory_id <= 0 {
        return Err(ApiError::BadRequest);
    }
    book_repository::create(&pool, &book).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_chapter(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(progress): Json<BookProgress>,
) -> ApiResult<StatusCode> {
    if progress.chapter_index < 0 {
        return Err(ApiError::BadRequest);
    }
    if !book_repository::update_chapter(&pool, id, progress.chapter_index).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
