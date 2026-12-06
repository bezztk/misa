use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::source::{
    CreateDocumentSourceRequest, CreateSourceRequest, CreateSourceResponse, Source,
    UpdateSourceTitleRequest,
};
use crate::repositories::source_repository;
use crate::services::{favicon_service, zotero_client};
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
    let parsed_url = parse_http_url(url).ok_or(ApiError::BadRequest)?;

    let metadata = zotero_client::translate_web(url).await?;
    // The first item describes the source. The response can also contain child items.
    let item = &metadata[0];
    let resource_type = item["itemType"].as_str().ok_or(ApiError::BadGateway)?;
    let favicon = favicon_service::fetch_favicon(parsed_url).await;
    let id = source_repository::create_source(
        &pool,
        resource_type,
        item["title"].as_str(),
        url,
        item["abstractNote"].as_str(),
        &metadata,
        favicon.as_ref(),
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

    let id = source_repository::create_document_source(&pool, title, &payload.file_path).await?;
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

pub async fn update_title(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<UpdateSourceTitleRequest>,
) -> ApiResult<StatusCode> {
    let title = payload.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !source_repository::update_title(&pool, id, title).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
