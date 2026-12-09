use crate::services::speech_service::{self, TranscriptionError};
use axum::{Json, body::Bytes, http::StatusCode, response::IntoResponse};
use serde_json::json;

pub const MAX_AUDIO_BYTES: usize = 128 * 1024 * 1024;

pub async fn transcribe(audio: Bytes) -> impl IntoResponse {
    match speech_service::transcribe(audio).await {
        Ok(text) => (StatusCode::OK, Json(json!({ "text": text }))),
        Err(TranscriptionError::InvalidAudio) => (
            StatusCode::UNPROCESSABLE_ENTITY,
            Json(json!({ "error": "Die Aufnahme konnte nicht gelesen werden oder ist leer." })),
        ),
        Err(TranscriptionError::Recognition) => (
            StatusCode::INTERNAL_SERVER_ERROR,
            Json(json!({ "error": "Die Spracherkennung konnte die Aufnahme nicht verarbeiten." })),
        ),
    }
}
