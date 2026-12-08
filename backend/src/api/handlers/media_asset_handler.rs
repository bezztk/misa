use axum::Json;
use axum::body::{Body, to_bytes};
use axum::extract::{Path, Query, State};
use axum::http::{HeaderMap, StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde::{Deserialize, Serialize};
use sqlx::PgPool;
use tokio::fs::File;
use tokio::io::{AsyncReadExt, AsyncSeekExt, SeekFrom};
use tokio_util::io::ReaderStream;

use super::file_handler::receive_file;
use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::media_asset::{AssetFilter, ICONS_ALBUM, MediaAlbum, MediaAsset};
use crate::repositories::media_asset_repository as repository;
use crate::services::file_storage::{self, StagingDirectory};
use crate::services::media_asset_service as service;

#[derive(Deserialize, Default)]
#[serde(rename_all = "snake_case")]
enum Filter {
    #[default]
    All,
    Favorites,
    Unassigned,
    Album,
    Icons,
}

#[derive(Deserialize)]
pub struct AssetQuery {
    #[serde(default)]
    filter: Filter,
    album_id: Option<i32>,
    before: Option<i32>,
}

#[derive(Serialize)]
pub struct AssetPage {
    assets: Vec<MediaAsset>,
    next: Option<i32>,
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
enum UploadAlbum {
    Icons,
}

#[derive(Deserialize)]
pub struct Upload {
    filename: String,
    system_album: Option<UploadAlbum>,
}

#[derive(Deserialize)]
pub struct Favorite {
    is_favorite: bool,
}

#[derive(Deserialize)]
pub struct RenameIcon {
    filename: String,
}

#[derive(Deserialize)]
pub struct AssetIds {
    ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct Assignment {
    ids: Vec<i32>,
    album_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct AlbumName {
    name: String,
}

impl AlbumName {
    fn valid(&self) -> ApiResult<&str> {
        let name = self.name.trim();
        crate::validation::valid_name(name, 200)
            .then_some(name)
            .ok_or(ApiError::BadRequest)
    }
}

fn valid_ids(mut ids: Vec<i32>) -> ApiResult<Vec<i32>> {
    ids.sort_unstable();
    ids.dedup();
    if ids.is_empty() || ids[0] <= 0 {
        return Err(ApiError::BadRequest);
    }
    Ok(ids)
}

fn changed(found: bool) -> ApiResult<StatusCode> {
    found
        .then_some(StatusCode::NO_CONTENT)
        .ok_or(ApiError::NotFound)
}

fn valid_icon_filename(filename: &str) -> bool {
    file_storage::valid_name(filename)
        && !filename.contains(['<', '>', '"', '|', '?', '*'])
        && !filename.chars().any(char::is_control)
        && std::path::Path::new(filename)
            .extension()
            .and_then(|extension| extension.to_str())
            .is_some_and(|extension| extension.eq_ignore_ascii_case("png"))
}

pub async fn list(
    State(pool): State<PgPool>,
    Query(query): Query<AssetQuery>,
) -> ApiResult<Json<AssetPage>> {
    let filter = match query.filter {
        Filter::All => AssetFilter::All,
        Filter::Favorites => AssetFilter::Favorites,
        Filter::Unassigned => AssetFilter::Unassigned,
        Filter::Album => AssetFilter::Album(query.album_id.ok_or(ApiError::BadRequest)?),
        Filter::Icons => AssetFilter::Icons,
    };
    let (assets, next) = repository::list(&pool, filter, query.before).await?;
    Ok(Json(AssetPage { assets, next }))
}

async fn asset(pool: &PgPool, id: i32) -> ApiResult<MediaAsset> {
    repository::get(pool, id).await?.ok_or(ApiError::NotFound)
}

pub async fn get(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Json<MediaAsset>> {
    Ok(Json(asset(&pool, id).await?))
}

pub async fn upload(
    State(pool): State<PgPool>,
    Query(query): Query<Upload>,
    body: Body,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if matches!(query.system_album, Some(UploadAlbum::Icons)) {
        if !valid_icon_filename(&query.filename) {
            return Err(ApiError::BadRequest);
        }
        let data = to_bytes(body, service::ICON_MAX_BYTES)
            .await
            .map_err(|_| ApiError::BadRequest)?;
        let (asset, data) = tokio::task::spawn_blocking(move || {
            let asset = service::prepare_icon(query.filename, &data)?;
            Ok::<_, ApiError>((asset, data))
        })
        .await
        .map_err(ApiError::internal)??;
        let album_id = repository::system_album_id(&pool, ICONS_ALBUM).await?;
        let id = repository::insert(&pool, &asset, Some(album_id), Some(&data)).await?;
        return Ok((StatusCode::CREATED, Json(IdResponse { id })));
    }
    let id = store_upload(pool, query.filename, body, None).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn upload_product_image(
    State(pool): State<PgPool>,
    Path(product_id): Path<i32>,
    Query(query): Query<Upload>,
    body: Body,
) -> ApiResult<StatusCode> {
    store_upload(pool, query.filename, body, Some(product_id)).await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn store_upload(
    pool: PgPool,
    filename: String,
    body: Body,
    product_id: Option<i32>,
) -> ApiResult<i32> {
    if !file_storage::valid_name(&filename) || filename.chars().any(char::is_control) {
        return Err(ApiError::BadRequest);
    }
    let root = service::root()?;
    let staging = StagingDirectory::new(&root).map_err(ApiError::internal)?;
    let file = File::create_new(staging.path().join(service::ORIGINAL))
        .await
        .map_err(ApiError::internal)?;
    receive_file(body, file).await?;
    let (staging, asset) = tokio::task::spawn_blocking(move || {
        let asset = service::prepare(staging.path(), filename, product_id.is_some())?;
        Ok::<_, ApiError>((staging, asset))
    })
    .await
    .map_err(ApiError::internal)??;
    service::publish(pool, root, staging, asset, product_id).await
}

pub async fn rename_icon(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(change): Json<RenameIcon>,
) -> ApiResult<StatusCode> {
    let filename = change.filename.trim();
    if !valid_icon_filename(filename) {
        return Err(ApiError::BadRequest);
    }
    changed(repository::rename_icon(&pool, id, filename).await?)
}

pub async fn set_favorite(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(change): Json<Favorite>,
) -> ApiResult<StatusCode> {
    changed(repository::set_favorite(&pool, id, change.is_favorite).await?)
}

pub async fn assign(
    State(pool): State<PgPool>,
    Json(change): Json<Assignment>,
) -> ApiResult<StatusCode> {
    let ids = valid_ids(change.ids)?;
    let count = repository::assign(&pool, &ids, change.album_id)
        .await
        .map_err(|error| {
            if error
                .as_database_error()
                .is_some_and(|db| db.is_foreign_key_violation())
            {
                ApiError::NotFound
            } else {
                error.into()
            }
        })?;
    changed(count == ids.len() as u64)
}

pub async fn delete(
    State(pool): State<PgPool>,
    Json(selection): Json<AssetIds>,
) -> ApiResult<StatusCode> {
    service::delete(pool, valid_ids(selection.ids)?).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn albums(State(pool): State<PgPool>) -> ApiResult<Json<Vec<MediaAlbum>>> {
    Ok(Json(repository::albums(&pool).await?))
}

pub async fn create_album(
    State(pool): State<PgPool>,
    Json(album): Json<AlbumName>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let id = repository::create_album(&pool, album.valid()?).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn rename_album(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(album): Json<AlbumName>,
) -> ApiResult<StatusCode> {
    changed(repository::rename_album(&pool, id, album.valid()?).await?)
}

pub async fn delete_album(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    changed(repository::delete_album(&pool, id).await?)
}

pub async fn thumbnail(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Response> {
    if asset(&pool, id).await?.data.is_some() {
        return Err(ApiError::NotFound);
    }
    let path = service::root()?
        .join(id.to_string())
        .join(service::THUMBNAIL);
    let file = File::open(path).await.map_err(ApiError::internal)?;
    Ok((
        [(header::CONTENT_TYPE, "image/jpeg")],
        Body::from_stream(ReaderStream::new(file)),
    )
        .into_response())
}

pub async fn image_preview(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    headers: HeaderMap,
) -> ApiResult<Response> {
    let asset = asset(&pool, id).await?;
    if asset.media_type != "image" {
        return Err(ApiError::BadRequest);
    }
    if asset.mime_type != "image/webp" {
        return serve_original(asset, headers).await;
    }
    let directory = service::root()?.join(id.to_string());
    let image = tokio::task::spawn_blocking(move || service::webp_preview(&directory))
        .await
        .map_err(ApiError::internal)??;
    Ok(([(header::CONTENT_TYPE, "image/png")], image).into_response())
}

pub async fn original(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    headers: HeaderMap,
) -> ApiResult<Response> {
    serve_original(asset(&pool, id).await?, headers).await
}

async fn serve_original(asset: MediaAsset, headers: HeaderMap) -> ApiResult<Response> {
    if let Some(data) = asset.data {
        return Ok(([(header::CONTENT_TYPE, asset.mime_type)], data).into_response());
    }
    let path = service::root()?
        .join(asset.id.to_string())
        .join(service::ORIGINAL);
    let mut file = File::open(path).await.map_err(ApiError::internal)?;
    let size = file.metadata().await.map_err(ApiError::internal)?.len();
    let mut response = Response::builder()
        .header(header::CONTENT_TYPE, asset.mime_type)
        .header(header::ACCEPT_RANGES, "bytes");
    let length = if let Some(range) = headers.get(header::RANGE) {
        let Some((start, end)) = range
            .to_str()
            .ok()
            .and_then(|range| byte_range(range, size))
        else {
            return response
                .status(StatusCode::RANGE_NOT_SATISFIABLE)
                .header(header::CONTENT_RANGE, format!("bytes */{size}"))
                .body(Body::empty())
                .map_err(ApiError::internal);
        };
        file.seek(SeekFrom::Start(start))
            .await
            .map_err(ApiError::internal)?;
        response = response
            .status(StatusCode::PARTIAL_CONTENT)
            .header(header::CONTENT_RANGE, format!("bytes {start}-{end}/{size}"));
        end - start + 1
    } else {
        size
    };
    response
        .header(header::CONTENT_LENGTH, length)
        .body(Body::from_stream(ReaderStream::new(file.take(length))))
        .map_err(ApiError::internal)
}

fn byte_range(range: &str, size: u64) -> Option<(u64, u64)> {
    let last = size.checked_sub(1)?;
    let (start, end) = range.strip_prefix("bytes=")?.split_once('-')?;
    if start.is_empty() {
        let suffix: u64 = end.parse().ok()?;
        return (suffix > 0).then_some((size.saturating_sub(suffix), last));
    }
    let start = start.parse().ok()?;
    let end = if end.is_empty() {
        last
    } else {
        end.parse::<u64>().ok()?.min(last)
    };
    (start <= end).then_some((start, end))
}
