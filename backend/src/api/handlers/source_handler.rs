use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::source::{
    CreateDocumentSourceRequest, CreateSourceRequest, CreateSourceResponse, Source,
    UpdateSourceRequest,
};
use crate::repositories::source_repository;
use crate::services::{favicon_service, tag_service};
use crate::validation::parse_http_url;

pub async fn get_sources(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Source>>> {
    let mut sources = source_repository::get_sources(&pool).await?;
    let appearances = sources
        .iter_mut()
        .flat_map(|source| &mut source.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(sources))
}

pub async fn get_node_sources(
    State(pool): State<PgPool>,
    Path(node_id): Path<i32>,
) -> ApiResult<Json<Vec<Source>>> {
    let mut sources = source_repository::get_node_sources(&pool, node_id).await?;
    let appearances = sources
        .iter_mut()
        .flat_map(|source| &mut source.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(sources))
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
    let id =
        source_repository::create_source(&pool, title, Some(url), None, favicon.as_deref()).await?;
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

    let id = source_repository::create_source(&pool, title, None, Some(&payload.file_path), None)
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
    if !source_repository::update_source(&pool, id, title).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
