use std::io::{self, ErrorKind};

use axum::Json;
use axum::body::Body;
use axum::extract::{Path, Query, State};
use axum::http::{HeaderMap, StatusCode, header};
use axum::response::{IntoResponse, Response};
use chrono::NaiveDateTime;
use http_body_util::{BodyExt, Limited};
use serde::{Deserialize, Serialize};
use sqlx::PgPool;
use tokio::fs::File;
use tokio::io::{AsyncReadExt, AsyncSeekExt, AsyncWriteExt, SeekFrom};
use tokio_util::io::ReaderStream;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::media_asset::{
    AssetFilter, ICONS_ALBUM, ImportMetadata, MediaAlbum, MediaAsset, MediaAssetCounts,
    UploadTarget,
};
use crate::repositories::media_asset_repository as repository;
use crate::services::file_storage::{self, StagingDirectory};
use crate::services::media_asset_service as service;
use crate::validation::parse_http_url;

#[derive(Deserialize, Default)]
#[serde(rename_all = "snake_case")]
enum Filter {
    #[default]
    All,
    Favorites,
    Unassigned,
    DanceVideos,
    BodyProgress,
    Album,
    Icons,
    Artworks,
}

#[derive(Deserialize)]
pub struct AssetQuery {
    #[serde(default)]
    filter: Filter,
    album_id: Option<i32>,
    before: Option<i32>,
    before_at: Option<NaiveDateTime>,
    title: Option<String>,
    person_id: Option<i32>,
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
    album_id: Option<i32>,
    #[serde(default)]
    body_progress: bool,
    title: Option<String>,
    source_url: Option<String>,
    #[serde(default)]
    is_favorite: bool,
}

#[derive(Deserialize)]
pub struct UploadFilename {
    filename: String,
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
pub struct MediaTitle {
    title: String,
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

pub(super) fn valid_filename(filename: &str) -> bool {
    file_storage::valid_name(filename)
        && !filename.contains(['<', '>', '"', '|', '?', '*'])
        && !filename.chars().any(char::is_control)
}

pub async fn counts(State(pool): State<PgPool>) -> ApiResult<Json<MediaAssetCounts>> {
    Ok(Json(repository::counts(&pool).await?))
}

pub async fn list(
    State(pool): State<PgPool>,
    Query(query): Query<AssetQuery>,
) -> ApiResult<Json<AssetPage>> {
    let filter = match query.filter {
        Filter::All => AssetFilter::All,
        Filter::Favorites => AssetFilter::Favorites,
        Filter::Unassigned => AssetFilter::Unassigned,
        Filter::DanceVideos => AssetFilter::DanceVideos,
        Filter::BodyProgress => AssetFilter::BodyProgress,
        Filter::Album => AssetFilter::Album(query.album_id.ok_or(ApiError::BadRequest)?),
        Filter::Icons => AssetFilter::Icons,
        Filter::Artworks => AssetFilter::Artworks {
            person_id: query.person_id,
        },
    };
    let icons = matches!(filter, AssetFilter::Icons);
    if matches!(filter, AssetFilter::BodyProgress)
        && query.before.is_some() != query.before_at.is_some()
    {
        return Err(ApiError::BadRequest);
    }
    let title = query
        .title
        .as_deref()
        .map(str::trim)
        .filter(|title| !title.is_empty());
    let (mut assets, next) =
        repository::list(&pool, filter, query.before, query.before_at, title).await?;
    if icons {
        for asset in &mut assets {
            asset.icon = service::read_icon_file(asset.storage_key).await?;
        }
    }
    Ok(Json(AssetPage { assets, next }))
}

async fn asset(pool: &PgPool, id: i32) -> ApiResult<MediaAsset> {
    repository::get(pool, id).await?.ok_or(ApiError::NotFound)
}

pub async fn get(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<Json<MediaAsset>> {
    let mut asset = asset(&pool, id).await?;
    if repository::image_in_system_album(&pool, id, ICONS_ALBUM).await? {
        asset.icon = service::read_icon_file(asset.storage_key).await?;
    }
    Ok(Json(asset))
}

pub async fn upload(
    State(pool): State<PgPool>,
    Query(query): Query<Upload>,
    body: Body,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let target = match (query.body_progress, query.system_album) {
        (true, None) if query.album_id.is_none() => UploadTarget::BodyProgress,
        (true, _) => return Err(ApiError::BadRequest),
        (false, Some(UploadAlbum::Icons)) => UploadTarget::Icon,
        (false, None) => UploadTarget::Gallery(query.album_id),
    };
    let optional_text = |text: Option<String>| {
        text.map(|value| value.trim().to_owned())
            .filter(|value| !value.is_empty())
    };
    let metadata = ImportMetadata {
        title: optional_text(query.title),
        source_url: optional_text(query.source_url),
        is_favorite: query.is_favorite,
    };
    if metadata
        .source_url
        .as_deref()
        .is_some_and(|url| parse_http_url(url).is_none())
    {
        return Err(ApiError::BadRequest);
    }
    let id = store_upload(pool, query.filename, body, target, metadata).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn upload_product_image(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Query(query): Query<UploadFilename>,
    body: Body,
) -> ApiResult<StatusCode> {
    store_upload(
        pool,
        query.filename,
        body,
        UploadTarget::Product(id),
        ImportMetadata::default(),
    )
    .await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn receive_file(mut body: Body, mut file: File) -> ApiResult<()> {
    while let Some(frame) = body.frame().await {
        let frame = frame.map_err(|_| ApiError::BadRequest)?;
        if let Ok(data) = frame.into_data() {
            file.write_all(&data).await.map_err(upload_write_error)?;
        }
    }
    file.flush().await.map_err(upload_write_error)
}

fn upload_write_error(error: io::Error) -> ApiError {
    match error.kind() {
        ErrorKind::InvalidInput
        | ErrorKind::InvalidFilename
        | ErrorKind::NotADirectory
        | ErrorKind::IsADirectory => ApiError::BadRequest,
        ErrorKind::NotFound => ApiError::NotFound,
        ErrorKind::PermissionDenied => ApiError::Forbidden,
        ErrorKind::AlreadyExists | ErrorKind::DirectoryNotEmpty => ApiError::Conflict,
        _ => ApiError::internal(error),
    }
}

async fn store_upload(
    pool: PgPool,
    filename: String,
    body: Body,
    target: UploadTarget,
    metadata: ImportMetadata,
) -> ApiResult<i32> {
    if !valid_filename(&filename) {
        return Err(ApiError::BadRequest);
    }
    let body = match target {
        UploadTarget::Gallery(_) | UploadTarget::BodyProgress | UploadTarget::Artwork(_) => body,
        UploadTarget::Icon => Body::new(Limited::new(body, 2 * 1024 * 1024)),
        UploadTarget::Product(_) => Body::new(Limited::new(body, 64 * 1024 * 1024)),
    };
    let root = service::root()?;
    let staging = StagingDirectory::new(&root).map_err(ApiError::internal)?;
    let file = File::create_new(staging.path().join(service::ORIGINAL))
        .await
        .map_err(ApiError::internal)?;
    receive_file(body, file).await?;
    let (staging, asset, target) = tokio::task::spawn_blocking(move || {
        let mut asset = service::prepare(staging.path(), filename, &target)?;
        asset.metadata = metadata;
        Ok::<_, ApiError>((staging, asset, target))
    })
    .await
    .map_err(ApiError::internal)??;
    service::publish(pool, root, staging, asset, target).await
}

pub async fn rename_icon(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(change): Json<RenameIcon>,
) -> ApiResult<StatusCode> {
    let filename = change.filename.trim();
    if !valid_filename(filename)
        || !std::path::Path::new(filename)
            .extension()
            .and_then(|extension| extension.to_str())
            .is_some_and(|extension| extension.eq_ignore_ascii_case("webp"))
    {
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

pub async fn set_title(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(change): Json<MediaTitle>,
) -> ApiResult<StatusCode> {
    let title = change.title.trim();
    changed(repository::set_title(&pool, id, (!title.is_empty()).then_some(title)).await?)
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
    let data = match repository::thumbnail(&pool, id).await? {
        Some(data) => data,
        None if repository::image_in_system_album(&pool, id, ICONS_ALBUM).await? => {
            service::read_icon(&pool, Some(id))
                .await?
                .ok_or(ApiError::NotFound)?
        }
        None => return Err(ApiError::NotFound),
    };
    Ok(([(header::CONTENT_TYPE, service::WEBP_MIME_TYPE)], data).into_response())
}

pub async fn original(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    headers: HeaderMap,
) -> ApiResult<Response> {
    serve_original(asset(&pool, id).await?, headers).await
}

async fn serve_original(asset: MediaAsset, headers: HeaderMap) -> ApiResult<Response> {
    let path = service::path(asset.storage_key, &asset.media_type, &asset.filename)?;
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
