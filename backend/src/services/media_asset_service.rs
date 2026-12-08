use std::io::{self, Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};

use axum::body::Bytes;
use chrono::{DateTime, NaiveDateTime};
use serde::Deserialize;
use sqlx::PgPool;
use tokio::fs;

use crate::api::error::{ApiError, ApiResult};
use crate::models::media_asset::{ICONS_ALBUM, IconAppearance, NewMediaAsset};
use crate::repositories::media_asset_repository as repository;
use crate::services::file_storage::{self, StagingDirectory};

pub const ORIGINAL: &str = "original";
pub const THUMBNAIL: &str = "thumbnail.jpg";
pub const ICON_MAX_BYTES: usize = 2 * 1024 * 1024;
const ICON_MAX_PIXELS: i32 = 4096 * 4096;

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

struct MediaFormat {
    mime_type: &'static str,
    demuxer: &'static str,
    image: bool,
}

impl MediaFormat {
    fn image(signature: &[u8]) -> Option<Self> {
        let (mime_type, demuxer) = match signature {
            [0xff, 0xd8, 0xff, ..] => ("image/jpeg", "jpeg_pipe"),
            [0x89, b'P', b'N', b'G', 0x0d, 0x0a, 0x1a, 0x0a, ..] => ("image/png", "png_pipe"),
            [b'G', b'I', b'F', b'8', b'7' | b'9', b'a', ..] => ("image/gif", "gif"),
            [b'B', b'M', ..] => ("image/bmp", "bmp_pipe"),
            [b'R', b'I', b'F', b'F', _, _, _, _, b'W', b'E', b'B', b'P', ..] => {
                ("image/webp", "webp_pipe")
            }
            _ => return None,
        };
        Some(Self { mime_type, demuxer, image: true })
    }

    fn detect(path: &Path, filename: &str) -> ApiResult<Self> {
        let mut signature = [0; 12];
        std::fs::File::open(path)
            .map_err(ApiError::internal)?
            .read_exact(&mut signature)
            .map_err(|error| match error.kind() {
                io::ErrorKind::UnexpectedEof => ApiError::BadRequest,
                _ => ApiError::internal(error),
            })?;
        if let Some(format) = Self::image(&signature) {
            return Ok(format);
        }
        let extension = Path::new(filename)
            .extension()
            .and_then(|value| value.to_str())
            .ok_or(ApiError::BadRequest)?;
        let (mime_type, demuxer) = match extension.to_ascii_lowercase().as_str() {
            "mp4" | "m4v" => ("video/mp4", "mov"),
            "mov" => ("video/quicktime", "mov"),
            "mkv" => ("video/x-matroska", "matroska"),
            "webm" => ("video/webm", "matroska"),
            "avi" => ("video/x-msvideo", "avi"),
            _ => return Err(ApiError::BadRequest),
        };
        Ok(Self {
            mime_type,
            demuxer,
            image: false,
        })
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

fn ffmpeg(directory: &Path, demuxer: &str) -> Command {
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
        "-i",
        ORIGINAL,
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

pub fn prepare(directory: &Path, filename: String) -> ApiResult<NewMediaAsset> {
    let format = MediaFormat::detect(&directory.join(ORIGINAL), &filename)?;
    let probe = run(Command::new("ffprobe").current_dir(directory).args([
        "-v",
        "error",
        "-protocol_whitelist",
        "file",
        "-f",
        format.demuxer,
        "-select_streams",
        "V:0",
        "-show_format",
        "-show_streams",
        "-of",
        "json",
        ORIGINAL,
    ]))?;
    let probe: Probe = serde_json::from_slice(&probe.stdout).map_err(|_| ApiError::BadRequest)?;
    let stream = probe.streams.first().ok_or(ApiError::BadRequest)?;
    if stream.width <= 0 || stream.height <= 0 {
        return Err(ApiError::BadRequest);
    }

    let duration_ms = if format.image {
        None
    } else {
        Some(
            [stream.duration.as_deref(), probe.format.duration.as_deref()]
                .into_iter()
                .flatten()
                .filter_map(|value| value.parse::<f64>().ok())
                .map(|seconds| (seconds * 1000.0).round())
                .find(|ms| (1.0..i64::MAX as f64).contains(ms))
                .ok_or(ApiError::BadRequest)? as i64,
        )
    };
    let thumbnail = run(ffmpeg(directory, format.demuxer).args([
        "-vf", "metadata=mode=print:key=ExifIFD/DateTimeOriginal:file=-,scale=256:256:force_original_aspect_ratio=increase:reset_sar=1,crop=256:256",
        "-c:v", "mjpeg", "-threads", "1", "-q:v", "3", "-update", "1", THUMBNAIL,
    ]))?;
    if !directory.join(THUMBNAIL).is_file() {
        return Err(ApiError::BadRequest);
    }
    let captured_at = String::from_utf8_lossy(&thumbnail.stdout)
        .lines()
        .find_map(|line| line.strip_prefix("ExifIFD/DateTimeOriginal="))
        .and_then(|date| NaiveDateTime::parse_from_str(date.trim(), "%Y:%m:%d %H:%M:%S").ok())
        .or_else(|| {
            [stream.tags.as_ref(), probe.format.tags.as_ref()]
                .into_iter()
                .flatten()
                .filter_map(|tags| tags.creation_time.as_deref())
                .find_map(|date| DateTime::parse_from_rfc3339(date).ok())
                .map(|date| date.naive_local())
        });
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
    let size = directory
        .join(ORIGINAL)
        .metadata()
        .map_err(ApiError::internal)?
        .len();
    Ok(NewMediaAsset {
        media_type: if format.image { "image" } else { "video" },
        filename,
        mime_type: format.mime_type,
        size_bytes: size as i64,
        width,
        height,
        duration_ms,
        captured_at,
    })
}

pub fn prepare_icon(filename: String, data: &[u8]) -> ApiResult<NewMediaAsset> {
    const PNG_HEADER: &[u8] = b"\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR";
    if data.len() < 33 || !data.starts_with(PNG_HEADER) {
        return Err(ApiError::BadRequest);
    }
    let width = i32::from_be_bytes(data[16..20].try_into().unwrap());
    let height = i32::from_be_bytes(data[20..24].try_into().unwrap());
    if width <= 0
        || height <= 0
        || i64::from(width) * i64::from(height) > i64::from(ICON_MAX_PIXELS)
    {
        return Err(ApiError::BadRequest);
    }

    let mut decoder = Command::new("ffmpeg")
        .args([
            "-nostdin",
            "-v",
            "error",
            "-xerror",
            "-threads",
            "1",
            "-err_detect",
            "crccheck+explode",
            "-protocol_whitelist",
            "pipe",
            "-f",
            "png_pipe",
            "-max_pixels",
            &ICON_MAX_PIXELS.to_string(),
            "-i",
            "pipe:0",
            "-frames:v",
            "1",
            "-f",
            "null",
            "-",
        ])
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .map_err(ApiError::internal)?;
    let written = decoder.stdin.take().unwrap().write_all(data);
    let status = decoder.wait().map_err(ApiError::internal)?;
    if !status.success() {
        return Err(ApiError::BadRequest);
    }
    written.map_err(ApiError::internal)?;

    Ok(NewMediaAsset {
        media_type: "image",
        filename,
        mime_type: "image/png",
        size_bytes: data.len() as i64,
        width,
        height,
        duration_ms: None,
        captured_at: None,
    })
}

pub fn webp_preview(directory: &Path) -> ApiResult<Vec<u8>> {
    Ok(run(ffmpeg(directory, "webp_pipe").args([
        "-vf",
        "scale=w='min(iw,4096)':h='min(ih,4096)':force_original_aspect_ratio=decrease:reset_sar=1",
        "-c:v",
        "png",
        "-threads",
        "1",
        "-f",
        "image2pipe",
        "pipe:1",
    ]))?
    .stdout)
}

pub fn product_image(data: Bytes, thumbnail: bool) -> ApiResult<(&'static str, Bytes)> {
    let format = MediaFormat::image(&data).ok_or(ApiError::BadRequest)?;
    if !thumbnail && format.mime_type != "image/webp" {
        return Ok((format.mime_type, data));
    }
    let staging = StagingDirectory::new(&std::env::temp_dir()).map_err(ApiError::internal)?;
    std::fs::write(staging.path().join(ORIGINAL), data).map_err(ApiError::internal)?;
    if !thumbnail {
        return Ok(("image/png", webp_preview(staging.path())?.into()));
    }
    let output = run(ffmpeg(staging.path(), format.demuxer).args([
        "-xerror", "-vf", "scale=256:256:force_original_aspect_ratio=increase:reset_sar=1,crop=256:256",
        "-c:v", "mjpeg", "-threads", "1", "-q:v", "3", "-f", "image2pipe", "pipe:1",
    ]))?;
    if output.stdout.is_empty() {
        return Err(ApiError::BadRequest);
    }
    Ok(("image/jpeg", output.stdout.into()))
}

pub async fn publish(
    pool: PgPool,
    root: PathBuf,
    mut staging: StagingDirectory,
    asset: NewMediaAsset,
) -> ApiResult<i32> {
    // Complete publication even when the response is no longer needed.
    tokio::spawn(async move {
        let mut tx = pool.begin().await?;
        let id = repository::insert(&mut *tx, &asset, None, None).await?;
        staging
            .relocate(root.join(id.to_string()))
            .map_err(ApiError::internal)?;
        tx.commit().await?;
        staging.keep();
        Ok(id)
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
        let file_ids: Vec<i32> = deleted
            .into_iter()
            .filter_map(|(id, stored_on_disk)| stored_on_disk.then_some(id))
            .collect();
        if file_ids.is_empty() {
            tx.commit().await?;
            return Ok(());
        }
        let root = root()?;
        let staging = StagingDirectory::new(&root).map_err(ApiError::internal)?;
        let mut relocated = Vec::new();
        for id in file_ids {
            let name = id.to_string();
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
