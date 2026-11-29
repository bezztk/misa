use crate::api::error::{ApiError, ApiResult};
use crate::models::book::{Book, BookAnnotation, BookProgress, CreateBook, CreateBookAnnotation};
use crate::repositories::book_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;
use uuid::Uuid;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Book>>> {
    Ok(Json(book_repository::list(&pool).await?))
}

pub async fn get(State(pool): State<PgPool>, Path(id): Path<Uuid>) -> ApiResult<Json<Book>> {
    let book = book_repository::get(&pool, id)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok(Json(book))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(book): Json<CreateBook>,
) -> ApiResult<StatusCode> {
    if book.title.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    book_repository::create(&pool, &book).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_chapter(
    State(pool): State<PgPool>,
    Path(id): Path<Uuid>,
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

pub async fn get_annotations(
    State(pool): State<PgPool>,
    Path((book_id, chapter_index)): Path<(Uuid, i32)>,
) -> ApiResult<Json<Vec<BookAnnotation>>> {
    if chapter_index < 0 {
        return Err(ApiError::BadRequest);
    }
    Ok(Json(
        book_repository::get_annotations(&pool, book_id, chapter_index).await?,
    ))
}

pub async fn create_annotation(
    State(pool): State<PgPool>,
    Path((book_id, chapter_index)): Path<(Uuid, i32)>,
    Json(annotation): Json<CreateBookAnnotation>,
) -> ApiResult<StatusCode> {
    if chapter_index < 0
        || annotation.start_offset < 0
        || annotation.end_offset <= annotation.start_offset
        || annotation.selected_text.trim().is_empty()
        || annotation
            .literary_entry
            .as_ref()
            .is_some_and(|entry| !entry.is_valid())
    {
        return Err(ApiError::BadRequest);
    }
    book_repository::create_annotation(&pool, book_id, chapter_index, &annotation).await?;
    Ok(StatusCode::CREATED)
}

pub async fn delete_annotation(
    State(pool): State<PgPool>,
    Path((book_id, annotation_id)): Path<(Uuid, i32)>,
) -> ApiResult<StatusCode> {
    if !book_repository::delete_annotation(&pool, book_id, annotation_id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
