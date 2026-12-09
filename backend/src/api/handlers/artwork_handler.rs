use axum::Json;
use axum::extract::{Multipart, Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;
use tokio::fs::File;
use tokio::io::AsyncWriteExt;

use super::media_asset_handler::valid_filename;
use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::artwork::ArtworkFields;
use crate::models::media_asset::{NewMediaAsset, UploadTarget};
use crate::repositories::artwork_repository;
use crate::services::file_storage::StagingDirectory;
use crate::services::media_asset_service as media;

pub async fn get(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<ArtworkFields>> {
    let fields = artwork_repository::get(&pool, id)
        .await?
        .ok_or(ApiError::NotFound)?;
    Ok(Json(fields))
}

pub async fn create(
    State(pool): State<PgPool>,
    multipart: Multipart,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let (fields, image) = receive(multipart).await?;
    let (staging, asset) = image.ok_or(ApiError::BadRequest)?;
    let id = media::publish(
        pool,
        media::root()?,
        staging,
        asset,
        UploadTarget::Artwork(fields),
    )
    .await
    .map_err(map_save_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    multipart: Multipart,
) -> ApiResult<StatusCode> {
    let (fields, image) = receive(multipart).await?;
    if let Some((staging, asset)) = image {
        media::replace_artwork_image(pool, media::root()?, staging, id, asset, fields)
            .await
            .map_err(map_save_error)?;
    } else if !artwork_repository::save(&pool, id, &fields, false)
        .await
        .map_err(|error| map_save_error(error.into()))?
    {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

fn map_save_error(error: ApiError) -> ApiError {
    if let ApiError::Internal(cause) = &error
        && cause.downcast_ref::<sqlx::Error>().is_some_and(|error| {
            error
                .as_database_error()
                .is_some_and(|error| error.is_foreign_key_violation())
        })
    {
        return ApiError::BadRequest;
    }
    error
}

async fn receive(
    mut multipart: Multipart,
) -> ApiResult<(ArtworkFields, Option<(StagingDirectory, NewMediaAsset)>)> {
    let mut fields: Option<ArtworkFields> = None;
    let mut image = None;
    while let Some(mut part) = multipart
        .next_field()
        .await
        .map_err(|_| ApiError::BadRequest)?
    {
        match part.name() {
            Some("metadata") if fields.is_none() => {
                let mut bytes = Vec::new();
                while let Some(chunk) = part.chunk().await.map_err(|_| ApiError::BadRequest)? {
                    if bytes.len() + chunk.len() > 2 * 1024 * 1024 {
                        return Err(ApiError::BadRequest);
                    }
                    bytes.extend_from_slice(&chunk);
                }
                fields = Some(serde_json::from_slice(&bytes).map_err(|_| ApiError::BadRequest)?);
            }
            Some("image") if image.is_none() => {
                let filename = part
                    .file_name()
                    .filter(|name| valid_filename(name))
                    .ok_or(ApiError::BadRequest)?
                    .to_owned();
                let staging = StagingDirectory::new(&media::root()?).map_err(ApiError::internal)?;
                let mut file = File::create_new(staging.path().join(media::ORIGINAL))
                    .await
                    .map_err(ApiError::internal)?;
                while let Some(bytes) = part.chunk().await.map_err(|_| ApiError::BadRequest)? {
                    file.write_all(&bytes).await.map_err(ApiError::internal)?;
                }
                file.flush().await.map_err(ApiError::internal)?;
                image = Some((staging, filename));
            }
            _ => return Err(ApiError::BadRequest),
        }
    }
    let mut fields = fields.ok_or(ApiError::BadRequest)?;
    fields.title = fields.title.trim().to_owned();
    if fields.title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if let Some((staging, filename)) = image {
        tokio::task::spawn_blocking(move || {
            let asset = media::prepare_artwork_image(staging.path(), filename)?;
            Ok((fields, Some((staging, asset))))
        })
        .await
        .map_err(ApiError::internal)?
    } else {
        Ok((fields, None))
    }
}
