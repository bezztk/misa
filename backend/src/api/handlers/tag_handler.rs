use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::tag::{
    ChangeEntityTagsRequest, EntityTagOptions, SaveTagClassificationRequest, SaveTagGroupRequest,
    SaveTagRequest, TagCatalog, TagReference, TagStatistic, TagStatisticsRequest,
};
use crate::repositories::tag_repository::{self as repository, SaveTagError};
use crate::services::tag_service;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<TagCatalog>> {
    let mut catalog = repository::list(&pool).await?;
    let appearances = catalog
        .tags
        .iter_mut()
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(catalog))
}

pub async fn tag_references(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<TagReference>>> {
    Ok(Json(
        repository::list_references(&pool, Some(id), None).await?,
    ))
}

pub async fn group_references(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<TagReference>>> {
    Ok(Json(
        repository::list_references(&pool, None, Some(id)).await?,
    ))
}

pub async fn entity_tags(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<EntityTagOptions>> {
    let mut options = repository::entity_tag_options(&pool, id)
        .await
        .map_err(save_error)?;
    let appearances = options
        .tags
        .iter_mut()
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(options))
}

pub async fn change_entity_tags(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<ChangeEntityTagsRequest>,
) -> ApiResult<StatusCode> {
    repository::change_entity_tags(&pool, id, &payload)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn entity_tag_statistics(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<TagStatisticsRequest>,
) -> ApiResult<Json<Vec<TagStatistic>>> {
    Ok(Json(
        repository::entity_tag_statistics(&pool, id, &payload.tag_ids).await?,
    ))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveTagRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    tag_service::validate_tag(&pool, &payload).await?;
    let id = repository::save(&pool, None, &payload)
        .await
        .map_err(save_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveTagRequest>,
) -> ApiResult<StatusCode> {
    tag_service::validate_tag(&pool, &payload).await?;
    repository::save(&pool, Some(id), &payload)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_group(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveTagGroupRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if payload.name.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }

    let id = repository::save_group(&pool, None, &payload)
        .await
        .map_err(save_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_group(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveTagGroupRequest>,
) -> ApiResult<StatusCode> {
    if payload.name.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }

    repository::save_group(&pool, Some(id), &payload)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_group_classification(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SaveTagClassificationRequest>,
) -> ApiResult<StatusCode> {
    repository::save_group_classification(&pool, id, &payload)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    repository::delete(&pool, id).await.map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete_group(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    repository::delete_group(&pool, id)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

fn save_error(error: SaveTagError) -> ApiError {
    match error {
        SaveTagError::NotFound => ApiError::NotFound,
        SaveTagError::InvalidParent | SaveTagError::InvalidAssignment => ApiError::BadRequest,
        SaveTagError::SystemTag => ApiError::Forbidden,
        SaveTagError::HasChildren => ApiError::Conflict,
        SaveTagError::Database(sqlx::Error::Database(error))
            if matches!(
                error.constraint(),
                Some("uq_tag_group_primary_classification" | "uq_tag_group_rating_classification")
            ) =>
        {
            ApiError::Conflict
        }
        SaveTagError::Database(sqlx::Error::Database(error))
            if error.is_foreign_key_violation() =>
        {
            ApiError::BadRequest
        }
        SaveTagError::Database(error) => error.into(),
    }
}
