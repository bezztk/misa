use crate::api::error::{ApiError, ApiResult};
use crate::models::context::{Context, SaveContextRequest};
use crate::repositories::context_repository;
use crate::services::media_asset_service::{
    icon_assignment_error, read_icon, validate_icon_appearance,
};
use crate::validation::valid_name;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

async fn validate_context(pool: &PgPool, context: &SaveContextRequest) -> ApiResult<()> {
    if !valid_name(&context.title, 150) {
        return Err(ApiError::BadRequest);
    }
    validate_icon_appearance(pool, &context.appearance).await
}

pub async fn get_contexts(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Context>>> {
    let mut contexts = context_repository::get_contexts(&pool).await?;
    for context in &mut contexts {
        context.icon = read_icon(&pool, context.icon_id).await?;
    }
    Ok(Json(contexts))
}

pub async fn create_context(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveContextRequest>,
) -> ApiResult<(StatusCode, Json<Context>)> {
    validate_context(&pool, &payload).await?;
    let mut context = context_repository::create_context(&pool, &payload)
        .await
        .map_err(icon_assignment_error)?;
    context.icon = read_icon(&pool, context.icon_id).await?;
    Ok((StatusCode::CREATED, Json(context)))
}

pub async fn update_context(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveContextRequest>,
) -> ApiResult<StatusCode> {
    validate_context(&pool, &payload).await?;
    if !context_repository::update_context(&pool, id, &payload)
        .await
        .map_err(icon_assignment_error)?
    {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_context(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !context_repository::delete_context(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
