use crate::services::flashcard_review_service::FlashcardServiceError;
use crate::services::tmdb_client::TmdbError;
use axum::http::StatusCode;
use axum::response::{IntoResponse, Response};

#[derive(Debug)]
pub enum ApiError {
    BadRequest,
    Forbidden,
    NotFound,
    Conflict,
    BadGateway,
    Internal(Box<dyn std::error::Error + Send + Sync>),
}

pub type ApiResult<T> = Result<T, ApiError>;

impl ApiError {
    pub fn internal(error: impl std::error::Error + Send + Sync + 'static) -> Self {
        Self::Internal(Box::new(error))
    }
}

impl IntoResponse for ApiError {
    fn into_response(self) -> Response {
        let status = match &self {
            Self::BadRequest => StatusCode::BAD_REQUEST,
            Self::Forbidden => StatusCode::FORBIDDEN,
            Self::NotFound => StatusCode::NOT_FOUND,
            Self::Conflict => StatusCode::CONFLICT,
            Self::BadGateway => StatusCode::BAD_GATEWAY,
            Self::Internal(error) => {
                eprintln!("Request failed: {error}");
                StatusCode::INTERNAL_SERVER_ERROR
            }
        };

        status.into_response()
    }
}

impl From<sqlx::Error> for ApiError {
    fn from(error: sqlx::Error) -> Self {
        Self::internal(error)
    }
}

impl From<fsrs::FSRSError> for ApiError {
    fn from(error: fsrs::FSRSError) -> Self {
        Self::internal(error)
    }
}

impl From<FlashcardServiceError> for ApiError {
    fn from(error: FlashcardServiceError) -> Self {
        match error {
            FlashcardServiceError::NotFound => Self::NotFound,
            FlashcardServiceError::SessionClosed => Self::Conflict,
            FlashcardServiceError::Database(error) => error.into(),
            FlashcardServiceError::Calculation(error) => error.into(),
        }
    }
}

impl From<TmdbError> for ApiError {
    fn from(error: TmdbError) -> Self {
        match error {
            TmdbError::NotFound => Self::NotFound,
            TmdbError::Upstream => Self::BadGateway,
            TmdbError::MissingCredentials => {
                Self::internal(std::io::Error::other("TMDB credentials missing"))
            }
        }
    }
}
