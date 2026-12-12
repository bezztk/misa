use std::io::{self, BufReader, Cursor};
use std::path::{Path, PathBuf};
use std::process::{Command, Output};

use chrono::DateTime;
use image::ImageFormat;
use serde::Deserialize;
use sqlx::PgPool;
use tokio::fs;

use crate::api::error::{ApiError, ApiResult};
use crate::models::artwork::ArtworkFields;
use crate::models::media_asset::{
    ICONS_ALBUM, IconAppearance, NewMediaAsset, PRODUCTS_ALBUM, UploadTarget,
};
use crate::repositories::media_asset_repository as repository;
use crate::repositories::{artwork_repository, product_repository};
use crate::services::file_storage::{self, StagingDirectory};
use crate::services::image_service;

pub const ORIGINAL: &str = "original";
const PROCESSED_IMAGE: &str = "processed.webp";
pub const WEBP_MIME_TYPE: &str = "image/webp";

pub async fn validate_icon_appearance(pool: &PgPool, appearance: &IconAppearance) -> ApiResult<()> {
    if let Some(color) = appearance.icon_color.as_deref()
        && (appearance.icon_id.is_none()
            || !color.strip_prefix('#').is_some_and(|hex| {
                hex.len() == 6 && hex.bytes().all(|byte| byte.is_ascii_hexdigit())
            }))
    {
        return Err(ApiError::BadRequest);
    }

    if let Some(id) = appearance.icon_id
        && !repository::image_in_system_album(pool, id, ICONS_ALBUM).await?
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

pub fn icon_assignment_error(error: sqlx::Error) -> ApiError {
    if error
        .as_database_error()
        .is_some_and(|db| db.is_foreign_key_violation())
    {
        ApiError::BadRequest
    } else {
        error.into()
    }
}

fn video_format(filename: &str) -> ApiResult<(&'static str, &'static str, &'static str)> {
    let extension = Path::new(filename)
        .extension()
        .and_then(|value| value.to_str())
        .ok_or(ApiError::BadRequest)?;
    match extension.to_ascii_lowercase().as_str() {
        "mp4" => Ok(("mp4", "video/mp4", "mov")),
        "m4v" => Ok(("m4v", "video/mp4", "mov")),
        "mov" => Ok(("mov", "video/quicktime", "mov")),
        "mkv" => Ok(("mkv", "video/x-matroska", "matroska")),
        "webm" => Ok(("webm", "video/webm", "matroska")),
        "avi" => Ok(("avi", "video/x-msvideo", "avi")),
        _ => Err(ApiError::BadRequest),
    }
}

fn storage_name(id: i32, media_type: &str, filename: &str) -> ApiResult<String> {
    if media_type == "image" {
        let extension = match Path::new(filename).extension().and_then(|value| value.to_str()) {
            Some("jpg") => "jpg",
            Some("gif") => "gif",
            _ => "webp",
        };
        return Ok(format!("{id}.{extension}"));
    }
    let (extension, _, _) = video_format(filename)?;
    Ok(format!("{id}.{extension}"))
}

pub fn path(id: i32, media_type: &str, filename: &str) -> ApiResult<PathBuf> {
    Ok(root()?.join(storage_name(id, media_type, filename)?))
}

pub async fn read_icon(id: Option<i32>) -> ApiResult<Option<Vec<u8>>> {
    let Some(id) = id else {
        return Ok(None);
    };
    match fs::read(path(id, "image", "")?).await {
        Ok(bytes) => Ok(Some(bytes)),
        Err(error) if error.kind() == io::ErrorKind::NotFound => Ok(None),
        Err(error) => Err(ApiError::internal(error)),
    }
}

#[derive(Deserialize)]
struct Probe {
    streams: Vec<VisualStream>,
    format: Container,
}

#[derive(Deserialize)]
struct VisualStream {
    width: i32,
    height: i32,
    duration: Option<String>,
    tags: Option<Tags>,
    #[serde(default)]
    side_data_list: Vec<SideData>,
}

#[derive(Deserialize)]
struct Container {
    duration: Option<String>,
    tags: Option<Tags>,
}

#[derive(Deserialize)]
struct Tags {
    creation_time: Option<String>,
}

#[derive(Deserialize)]
struct SideData {
    rotation: Option<f64>,
}

pub fn root() -> ApiResult<PathBuf> {
    Ok(file_storage::app_data_path()
        .map_err(ApiError::internal)?
        .join("media-assets"))
}

fn run(command: &mut Command) -> ApiResult<Output> {
    let output = command.output().map_err(ApiError::internal)?;
    if output.status.success() {
        Ok(output)
    } else {
        eprintln!(
            "Media processing failed: {}",
            String::from_utf8_lossy(&output.stderr)
        );
        Err(ApiError::BadRequest)
    }
}

fn ffmpeg(directory: &Path, demuxer: &str, input: &Path, seek: Option<f64>) -> Command {
    let mut command = Command::new("ffmpeg");
    command.current_dir(directory).args([
        "-nostdin",
        "-v",
        "error",
        "-filter_threads",
        "1",
        "-threads",
        "1",
        "-protocol_whitelist",
        "file",
        "-f",
        demuxer,
    ]);
    if let Some(seconds) = seek {
        command.args(["-ss", &format!("{seconds:.4}")]);
    }
    command.arg("-i").arg(input).args([
        "-map",
        "0:V:0",
        "-frames:v",
        "1",
        "-an",
        "-sn",
        "-dn",
    ]);
    command
}

pub fn prepare(
    directory: &Path,
    filename: String,
    target: &UploadTarget,
) -> ApiResult<NewMediaAsset> {
    prepare_upload(
        directory,
        filename,
        matches!(target, UploadTarget::Icon),
        matches!(target, UploadTarget::Gallery(_)),
    )
}

pub fn prepare_artwork_image(directory: &Path, filename: String) -> ApiResult<NewMediaAsset> {
    prepare_upload(directory, filename, false, false)
}

pub(super) fn prepare_fitness_media(
    directory: &Path,
    filename: &str,
    format: ImageFormat,
) -> ApiResult<NewMediaAsset> {
    let (extension, mime_type) = match format {
        ImageFormat::Jpeg => ("jpg", "image/jpeg"),
        ImageFormat::Gif => ("gif", "image/gif"),
        _ => return Err(ApiError::BadRequest),
    };
    let file = std::fs::File::open(directory.join(ORIGINAL)).map_err(ApiError::internal)?;
    let size = file.metadata().map_err(ApiError::internal)?.len();
    let reader = image_service::reader(BufReader::new(file)).map_err(ApiError::internal)?;
    if reader.format() != Some(format) {
        return Err(ApiError::BadRequest);
    }
    let (image, captured_at) = image_service::decode(reader).map_err(ApiError::internal)?;
    let thumbnail = image_service::encode_webp(&image).map_err(ApiError::internal)?;
    Ok(NewMediaAsset {
        media_type: "image",
        filename: Path::new(filename)
            .with_extension(extension)
            .to_string_lossy()
            .into_owned(),
        mime_type,
        size_bytes: size as i64,
        width: image.width() as i32,
        height: image.height() as i32,
        duration_ms: None,
        captured_at,
        thumbnail: Some(thumbnail),
        metadata: Default::default(),
    })
}

fn prepare_upload(
    directory: &Path,
    filename: String,
    icon: bool,
    allow_video: bool,
) -> ApiResult<NewMediaAsset> {
    let file = std::fs::File::open(directory.join(ORIGINAL)).map_err(ApiError::internal)?;
    let reader = image_service::reader(BufReader::new(file)).map_err(ApiError::internal)?;
    if reader.format().is_some() {
        let (image, captured_at) =
            image_service::decode(reader).map_err(|_| ApiError::BadRequest)?;
        let image = if icon {
            image_service::fit(image, 128, 128)
        } else {
            image
        };
        let thumbnail = if icon {
            None
        } else {
            Some(image_service::thumbnail(&image).map_err(ApiError::internal)?)
        };
        let data = image_service::encode_webp(&image).map_err(|_| ApiError::BadRequest)?;
        std::fs::write(directory.join(PROCESSED_IMAGE), &data).map_err(ApiError::internal)?;
        return Ok(NewMediaAsset {
            media_type: "image",
            filename: Path::new(&filename)
                .with_extension("webp")
                .to_string_lossy()
                .into_owned(),
            mime_type: WEBP_MIME_TYPE,
            size_bytes: data.len() as i64,
            width: image.width() as i32,
            height: image.height() as i32,
            duration_ms: None,
            captured_at,
            thumbnail,
            metadata: Default::default(),
        });
    }
    if !allow_video {
        return Err(ApiError::BadRequest);
    }
    prepare_video(directory, filename)
}

struct VideoMetadata {
    width: i32,
    height: i32,
    duration_ms: i64,
    captured_at: Option<chrono::NaiveDateTime>,
}

fn video_metadata(directory: &Path, input: &str, demuxer: &str) -> ApiResult<VideoMetadata> {
    let probe = run(Command::new("ffprobe").current_dir(directory).args([
        "-v",
        "error",
        "-protocol_whitelist",
        "file",
        "-f",
        demuxer,
        "-select_streams",
        "V:0",
        "-show_format",
        "-show_streams",
        "-of",
        "json",
        "-i",
        input,
    ]))?;
    let probe: Probe = serde_json::from_slice(&probe.stdout).map_err(|_| ApiError::BadRequest)?;
    let stream = probe.streams.first().ok_or(ApiError::BadRequest)?;
    if stream.width <= 0 || stream.height <= 0 {
        return Err(ApiError::BadRequest);
    }

    let duration_ms = [stream.duration.as_deref(), probe.format.duration.as_deref()]
        .into_iter()
        .flatten()
        .filter_map(|value| value.parse::<f64>().ok())
        .map(|seconds| (seconds * 1000.0).round())
        .find(|ms| (1.0..i64::MAX as f64).contains(ms))
        .ok_or(ApiError::BadRequest)? as i64;
    let captured_at = [stream.tags.as_ref(), probe.format.tags.as_ref()]
        .into_iter()
        .flatten()
        .filter_map(|tags| tags.creation_time.as_deref())
        .find_map(|date| DateTime::parse_from_rfc3339(date).ok())
        .map(|date| date.naive_local());
    let rotate = stream
        .side_data_list
        .iter()
        .filter_map(|data| data.rotation)
        .any(|angle| angle.rem_euclid(180.0).round() == 90.0);
    let (width, height) = if rotate {
        (stream.height, stream.width)
    } else {
        (stream.width, stream.height)
    };
    Ok(VideoMetadata {
        width,
        height,
        duration_ms,
        captured_at,
    })
}

pub(super) fn check_video(directory: &Path, filename: &str) -> ApiResult<()> {
    let (_, _, demuxer) = video_format(filename)?;
    video_metadata(directory, filename, demuxer).map(drop)
}

pub(super) fn prepare_video(directory: &Path, filename: String) -> ApiResult<NewMediaAsset> {
    let (_, mime_type, demuxer) = video_format(&filename)?;
    let metadata = video_metadata(directory, ORIGINAL, demuxer)?;
    let size = image_service::THUMBNAIL_SIZE;
    let filter = format!(
        "scale={size}:{size}:force_original_aspect_ratio=increase:reset_sar=1,crop={size}:{size}"
    );
    let mut command = ffmpeg(directory, demuxer, Path::new(ORIGINAL), None);
    let thumbnail = video_thumbnail(&mut command, &filter)?;
    let size = directory
        .join(ORIGINAL)
        .metadata()
        .map_err(ApiError::internal)?
        .len();
    Ok(NewMediaAsset {
        media_type: "video",
        filename,
        mime_type,
        size_bytes: size as i64,
        width: metadata.width,
        height: metadata.height,
        duration_ms: Some(metadata.duration_ms),
        captured_at: metadata.captured_at,
        thumbnail: Some(thumbnail),
        metadata: Default::default(),
    })
}

pub(super) fn dance_thumbnail(id: i32, filename: &str, duration_ms: i64) -> ApiResult<Vec<u8>> {
    let (_, _, demuxer) = video_format(filename)?;
    let input = PathBuf::from(storage_name(id, "video", filename)?);
    // Keep about two thirds of the centered 16:9 frame.
    let filter = "scale=704:396:force_original_aspect_ratio=increase:reset_sar=1,crop=480:270";
    let mut command = ffmpeg(&root()?, demuxer, &input, Some(duration_ms as f64 / 2000.0));
    video_thumbnail(&mut command, filter)
}

fn video_thumbnail(command: &mut Command, filter: &str) -> ApiResult<Vec<u8>> {
    let frame = run(command.args([
        "-vf",
        filter,
        "-c:v",
        "bmp",
        "-threads",
        "1",
        "-f",
        "image2pipe",
        "pipe:1",
    ]))?;
    let reader = image_service::reader(Cursor::new(frame.stdout)).map_err(ApiError::internal)?;
    let (image, _) = image_service::decode(reader).map_err(|_| ApiError::BadRequest)?;
    image_service::encode_webp(&image).map_err(ApiError::internal)
}

pub(super) async fn publish_file(
    staging: &StagingDirectory,
    asset: &NewMediaAsset,
    destination: &Path,
) -> ApiResult<()> {
    let source = if asset.mime_type == WEBP_MIME_TYPE {
        PROCESSED_IMAGE
    } else {
        ORIGINAL
    };
    fs::rename(staging.path().join(source), destination)
        .await
        .map_err(ApiError::internal)
}

pub async fn publish(
    pool: PgPool,
    root: PathBuf,
    staging: StagingDirectory,
    asset: NewMediaAsset,
    target: UploadTarget,
) -> ApiResult<i32> {
    // Complete publication even when the response is no longer needed.
    tokio::spawn(async move {
        let mut tx = pool.begin().await?;
        let album_id = match target {
            UploadTarget::Gallery(album_id) => {
                if let Some(id) = album_id
                    && !repository::user_album_exists(&mut tx, id).await?
                {
                    return Err(ApiError::BadRequest);
                }
                album_id
            }
            UploadTarget::Artwork(_) => None,
            UploadTarget::Icon => Some(repository::system_album_id(&mut *tx, ICONS_ALBUM).await?),
            UploadTarget::Product(_) => {
                Some(repository::system_album_id(&mut *tx, PRODUCTS_ALBUM).await?)
            }
        };
        let id = repository::insert(&mut *tx, &asset, album_id).await?;
        match target {
            UploadTarget::Product(product_id) => {
                if !product_repository::set_image(&mut *tx, product_id, Some(id)).await? {
                    return Err(ApiError::NotFound);
                }
            }
            UploadTarget::Artwork(fields) => {
                artwork_repository::save(&mut *tx, id, &fields, true).await?;
            }
            _ => {}
        }
        let destination = root.join(storage_name(id, asset.media_type, &asset.filename)?);
        publish_file(&staging, &asset, &destination).await?;
        if let Err(error) = tx.commit().await {
            if let Err(cleanup) = fs::remove_file(&destination).await {
                eprintln!("Could not remove unpublished media asset {id}: {cleanup}");
            }
            return Err(error.into());
        }
        Ok(id)
    })
    .await
    .map_err(ApiError::internal)?
}

pub async fn replace_artwork_image(
    pool: PgPool,
    root: PathBuf,
    staging: StagingDirectory,
    id: i32,
    asset: NewMediaAsset,
    fields: ArtworkFields,
) -> ApiResult<()> {
    tokio::spawn(async move {
        let mut tx = pool.begin().await?;
        if !repository::replace_artwork_image(&mut tx, id, &asset).await?
            || !artwork_repository::save(&mut *tx, id, &fields, false).await?
        {
            return Err(ApiError::NotFound);
        }

        let name = storage_name(id, asset.media_type, &asset.filename)?;
        let destination = root.join(&name);
        fs::copy(&destination, staging.path().join(&name))
            .await
            .map_err(ApiError::internal)?;
        fs::rename(staging.path().join(PROCESSED_IMAGE), &destination)
            .await
            .map_err(ApiError::internal)?;
        if let Err(error) = tx.commit().await {
            restore(&root, staging, &[name]).await;
            return Err(error.into());
        }
        Ok(())
    })
    .await
    .map_err(ApiError::internal)?
}

pub async fn delete(pool: PgPool, ids: Vec<i32>) -> ApiResult<()> {
    tokio::spawn(async move {
        let mut tx = pool.begin().await?;
        let deleted = repository::delete(&mut tx, &ids).await.map_err(|error| {
            if error
                .as_database_error()
                .is_some_and(|db| db.is_foreign_key_violation())
            {
                ApiError::Conflict
            } else {
                error.into()
            }
        })?;
        if deleted.len() != ids.len() {
            return Err(ApiError::NotFound);
        }
        let names = deleted
            .into_iter()
            .map(|(id, media_type, filename)| storage_name(id, &media_type, &filename))
            .collect::<ApiResult<Vec<_>>>()?;
        let root = root()?;
        let staging = StagingDirectory::new(&root).map_err(ApiError::internal)?;
        let mut relocated = Vec::new();
        for name in names {
            match fs::rename(root.join(&name), staging.path().join(&name)).await {
                Ok(()) => relocated.push(name),
                Err(error) if error.kind() == io::ErrorKind::NotFound => (),
                Err(error) => {
                    restore(&root, staging, &relocated).await;
                    return Err(ApiError::internal(error));
                }
            }
        }
        if let Err(error) = tx.commit().await {
            restore(&root, staging, &relocated).await;
            return Err(error.into());
        }
        Ok(())
    })
    .await
    .map_err(ApiError::internal)?
}

async fn restore(root: &Path, staging: StagingDirectory, relocated: &[String]) {
    let mut restored = true;
    for name in relocated {
        if let Err(error) = fs::rename(staging.path().join(name), root.join(name)).await {
            eprintln!("Could not restore media asset {name}: {error}");
            restored = false;
        }
    }
    if !restored {
        staging.keep();
    }
}
