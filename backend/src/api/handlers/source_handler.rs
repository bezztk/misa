use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::source::{
    CreateDocumentSourceRequest, CreateSourceRequest, CreateSourceResponse, SaveSourceCategory,
    Source, SourceCategory, UpdateSourceRequest,
};
use crate::repositories::source_repository;
use crate::services::favicon_service;
use crate::validation::parse_http_url;

pub async fn get_sources(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Source>>> {
    Ok(Json(source_repository::get_sources(&pool).await?))
}

pub async fn get_node_sources(
    State(pool): State<PgPool>,
    Path(node_id): Path<i32>,
) -> ApiResult<Json<Vec<Source>>> {
    Ok(Json(
        source_repository::get_node_sources(&pool, node_id).await?,
    ))
}

pub async fn link_node_source(
    State(pool): State<PgPool>,
    Path((node_id, source_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    source_repository::link_node_source(&pool, node_id, source_id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn unlink_node_source(
    State(pool): State<PgPool>,
    Path((node_id, source_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    source_repository::unlink_node_source(&pool, node_id, source_id).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_source(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateSourceRequest>,
) -> ApiResult<(StatusCode, Json<CreateSourceResponse>)> {
    let url = payload.url.trim();
    let title = payload.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    let parsed_url = parse_http_url(url).ok_or(ApiError::BadRequest)?;

    let favicon = favicon_service::fetch_favicon(parsed_url).await;
    let id = source_repository::create_source(
        &pool,
        title,
        url,
        payload.category_id,
        favicon.as_deref(),
    )
    .await?;
    Ok((StatusCode::CREATED, Json(CreateSourceResponse { id })))
}

pub async fn create_document_source(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateDocumentSourceRequest>,
) -> ApiResult<(StatusCode, Json<CreateSourceResponse>)> {
    let title = payload.title.trim();
    let Some((folder, filename)) = payload
        .file_path
        .strip_prefix("sources/")
        .and_then(|path| path.split_once('/'))
    else {
        return Err(ApiError::BadRequest);
    };
    if title.is_empty()
        || !folder
            .parse::<i64>()
            .is_ok_and(|id| id > 0 && id.to_string() == folder)
        || filename.trim_end_matches([' ', '.']).is_empty()
        || filename.contains(['/', '\\', ':', '\0'])
    {
        return Err(ApiError::BadRequest);
    }

    let id = source_repository::create_document_source(
        &pool,
        title,
        &payload.file_path,
        payload.category_id,
    )
    .await?;
    Ok((StatusCode::CREATED, Json(CreateSourceResponse { id })))
}

pub async fn delete_source(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !source_repository::delete_source(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_source(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<UpdateSourceRequest>,
) -> ApiResult<StatusCode> {
    let title = payload.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !source_repository::update_source(&pool, id, title, payload.category_id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn get_categories(State(pool): State<PgPool>) -> ApiResult<Json<Vec<SourceCategory>>> {
    Ok(Json(source_repository::get_categories(&pool).await?))
}

pub async fn create_category(
    State(pool): State<PgPool>,
    Json(category): Json<SaveSourceCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    source_repository::create_category(&pool, name).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(category): Json<SaveSourceCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !source_repository::update_category(&pool, id, name).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    if !source_repository::delete_category(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
