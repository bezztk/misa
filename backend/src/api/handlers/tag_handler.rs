use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::tag::{
    ChangeEntityTagsRequest, EntityTagOptions, SaveTagGroupRequest, SaveTagRequest,
    SystemTagTypesRequest, TagCatalog, TagReference,
};
use crate::repositories::tag_repository::{self as repository, SaveTagError};
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<TagCatalog>> {
    Ok(Json(repository::list(&pool).await?))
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
    Ok(Json(
        repository::entity_tag_options(&pool, id)
            .await
            .map_err(save_error)?,
    ))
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

pub async fn create(
    State(pool): State<PgPool>,
    Json(payload): Json<SaveTagRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if payload.name.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }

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
    if payload.name.trim().is_empty() {
        return Err(ApiError::BadRequest);
    }

    repository::save(&pool, Some(id), &payload)
        .await
        .map_err(save_error)?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn set_system_tag_types(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<SystemTagTypesRequest>,
) -> ApiResult<StatusCode> {
    repository::set_system_tag_types(&pool, id, &payload.entity_type_ids)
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
            if error.is_foreign_key_violation() =>
        {
            ApiError::BadRequest
        }
        SaveTagError::Database(error) => error.into(),
    }
}
