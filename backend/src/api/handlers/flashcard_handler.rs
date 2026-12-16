use crate::api::error::{ApiError, ApiResult};
use crate::models::flashcard::{
    CreateFlashcardRequest, EditableFlashcard, EndFlashcardSessionRequest, FlashcardField,
    FlashcardFieldUpdate, FlashcardFieldUpdateRequest, FlashcardListItem, FlashcardQueueItem,
    FlashcardSession, ReviewFlashcardRequest,
};
use crate::repositories::{flashcard_repository, flashcard_session_repository};
use crate::services::flashcard_review_service;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use serde_json::{Value, json};
use sqlx::PgPool;

pub async fn get_due_flashcards(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<FlashcardQueueItem>>> {
    Ok(Json(
        flashcard_review_service::get_due_flashcards(&pool).await?,
    ))
}

pub async fn get_all_flashcards(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<FlashcardListItem>>> {
    Ok(Json(flashcard_repository::get_all_flashcards(&pool).await?))
}

pub async fn create_flashcard(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateFlashcardRequest>,
) -> ApiResult<(StatusCode, Json<EditableFlashcard>)> {
    save_flashcard(&pool, None, payload).await
}

pub async fn create_node_flashcard(
    State(pool): State<PgPool>,
    Path(node_id): Path<i32>,
    Json(payload): Json<CreateFlashcardRequest>,
) -> ApiResult<(StatusCode, Json<EditableFlashcard>)> {
    save_flashcard(&pool, Some(node_id), payload).await
}

async fn save_flashcard(
    pool: &PgPool,
    node_id: Option<i32>,
    payload: CreateFlashcardRequest,
) -> ApiResult<(StatusCode, Json<EditableFlashcard>)> {
    if payload.front.trim().is_empty() || payload.back.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }

    let flashcard =
        flashcard_repository::create_flashcard(pool, node_id, &payload.front, &payload.back)
            .await?;

    Ok((StatusCode::CREATED, Json(flashcard)))
}

pub async fn get_flashcards(
    State(pool): State<PgPool>,
    Path(node_id): Path<i32>,
) -> ApiResult<Json<Vec<EditableFlashcard>>> {
    Ok(Json(
        flashcard_repository::get_flashcards(&pool, node_id).await?,
    ))
}

pub async fn update_flashcard_field(
    State(pool): State<PgPool>,
    Path((id, field_id)): Path<(i32, i32)>,
    Json(payload): Json<FlashcardFieldUpdateRequest>,
) -> ApiResult<StatusCode> {
    let field = FlashcardField::try_from(field_id).map_err(|_| ApiError::BadRequest)?;
    let value =
        serde_json::from_value::<String>(payload.value).map_err(|_| ApiError::BadRequest)?;
    if value.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }
    let update = match field {
        FlashcardField::Front => FlashcardFieldUpdate::Front(value.trim().to_string()),
        FlashcardField::Back => FlashcardFieldUpdate::Back(value.trim().to_string()),
    };

    if !flashcard_repository::update_flashcard_field(&pool, id, update).await? {
        return Err(ApiError::NotFound);
    }

    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_flashcard(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !flashcard_repository::delete_flashcard(&pool, id).await? {
        return Err(ApiError::NotFound);
    }

    Ok(StatusCode::NO_CONTENT)
}

pub async fn review_flashcard(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<ReviewFlashcardRequest>,
) -> ApiResult<StatusCode> {
    if !(1..=4).contains(&payload.rating) || payload.duration_ms < 0 {
        return Err(ApiError::BadRequest);
    }

    flashcard_review_service::review_flashcard(
        &pool,
        id,
        payload.session_id,
        payload.rating,
        payload.duration_ms,
    )
    .await?;

    Ok(StatusCode::CREATED)
}

pub async fn get_finished_sessions(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<FlashcardSession>>> {
    Ok(Json(flashcard_session_repository::get_finished_sessions(&pool).await?))
}

pub async fn start_session(State(pool): State<PgPool>) -> ApiResult<(StatusCode, Json<Value>)> {
    let session_id = flashcard_session_repository::start_session(&pool).await?;
    Ok((StatusCode::CREATED, Json(json!({ "id": session_id }))))
}

pub async fn end_session(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<EndFlashcardSessionRequest>,
) -> ApiResult<StatusCode> {
    flashcard_session_repository::end_sessions(&pool, Some(id), payload.inactive).await?;
    Ok(StatusCode::NO_CONTENT)
}
