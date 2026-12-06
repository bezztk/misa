use std::fs;
use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicU64, Ordering};

use reqwest::Url;
use serde::Deserialize;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::music::{NewTrack, Track};
use crate::repositories::{entity_repository, music_repository};
use crate::services::file_storage;

pub async fn import_track(pool: &PgPool, url: &str) -> ApiResult<Track> {
    let youtube_id = youtube_id(url).ok_or(ApiError::BadRequest)?;
    if music_repository::track_exists(pool, &youtube_id).await? {
        return Err(ApiError::Conflict);
    }

    let download = tokio::task::spawn_blocking(move || download_track(youtube_id))
        .await
        .map_err(ApiError::internal)??;

    // Let file publication and the transaction finish if the request is cancelled.
    let pool = pool.clone();
    tokio::spawn(async move { store_track(&pool, download).await })
        .await
        .map_err(ApiError::internal)?
}

fn youtube_id(input: &str) -> Option<String> {
    let url = Url::parse(input.trim()).ok()?;
    if !matches!(url.scheme(), "http" | "https")
        || !url.username().is_empty()
        || url.password().is_some()
        || url.port().is_some()
    {
        return None;
    }

    let id = match url.host_str()? {
        "youtu.be" => url.path().strip_prefix('/')?.to_owned(),
        "youtube.com" | "www.youtube.com" | "m.youtube.com" | "music.youtube.com" => {
            if url.path() == "/watch" {
                let mut ids = url.query_pairs().filter(|(key, _)| key == "v");
                let (_, id) = ids.next()?;
                if ids.next().is_some() {
                    return None;
                }
                id.into_owned()
            } else {
                let (kind, id) = url.path().strip_prefix('/')?.split_once('/')?;
                if !matches!(kind, "shorts" | "embed" | "live") {
                    return None;
                }
                id.to_owned()
            }
        }
        _ => return None,
    };

    (id.len() == 11
        && id
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_')))
    .then_some(id)
}

struct DownloadDirectory(PathBuf);

fn temporary_name(prefix: &str, suffix: &str) -> String {
    static NEXT_NUMBER: AtomicU64 = AtomicU64::new(1);
    let process_id = std::process::id();
    let number = NEXT_NUMBER.fetch_add(1, Ordering::Relaxed);
    format!("{prefix}{process_id}-{number}{suffix}")
}

impl DownloadDirectory {
    fn new(music_root: &Path) -> io::Result<Self> {
        fs::create_dir_all(music_root)?;
        loop {
            let path = music_root.join(temporary_name(".import-", ""));
            match fs::create_dir(&path) {
                Ok(()) => return Ok(Self(path)),
                Err(error) if error.kind() == ErrorKind::AlreadyExists => continue,
                Err(error) => return Err(error),
            }
        }
    }
}

impl Drop for DownloadDirectory {
    fn drop(&mut self) {
        if let Err(error) = fs::remove_dir_all(&self.0) {
            eprintln!("Could not remove temporary music download: {error}");
        }
    }
}

struct DownloadedTrack {
    directory: DownloadDirectory,
    music_root: PathBuf,
    info: DownloadInfo,
    duration: i32,
    thumbnail: Option<Vec<u8>>,
}

#[derive(Deserialize)]
struct DownloadInfo {
    id: String,
    title: String,
    duration: f64,
    channel_url: Option<String>,
    channel: Option<String>,
    upload_date: Option<String>,
    view_count: Option<i64>,
    like_count: Option<i64>,
}

const METADATA_OUTPUT: &str =
    "after_move:%(.{id,title,duration,channel_url,channel,upload_date,view_count,like_count})j";

fn download_track(youtube_id: String) -> ApiResult<DownloadedTrack> {
    let music_root = file_storage::app_data_path()
        .map_err(ApiError::internal)?
        .join("music");
    let directory = DownloadDirectory::new(&music_root).map_err(ApiError::internal)?;
    let url = format!("https://www.youtube.com/watch?v={youtube_id}");
    let output = Command::new("yt-dlp")
        .current_dir(&directory.0)
        .stdin(Stdio::null())
        .args([
            "--ignore-config",
            "--no-cache-dir",
            "--encoding",
            "utf-8",
            "--no-js-runtimes",
            "--js-runtimes",
            "node",
            "--no-playlist",
            "--match-filter",
            "!is_live & duration > 0",
            "-f",
            "bestaudio[ext=m4a]/bestaudio/best[height<=360]/18",
            "-x",
            "--audio-format",
            "m4a",
            "--audio-quality",
            "0",
            "--embed-thumbnail",
            "--embed-metadata",
            "--print",
            "after_move:filepath",
            "--print",
            METADATA_OUTPUT,
            "-o",
            "%(id)s.%(ext)s",
            "--",
            &url,
        ])
        .output()
        .map_err(ApiError::internal)?;
    if !output.status.success() {
        eprintln!("yt-dlp failed: {}", String::from_utf8_lossy(&output.stderr));
        return Err(ApiError::BadGateway);
    }

    let stdout = std::str::from_utf8(&output.stdout).map_err(|_| ApiError::BadGateway)?;
    let mut lines = stdout.lines();
    let (Some(filepath), Some(json), None) = (lines.next(), lines.next(), lines.next()) else {
        return Err(ApiError::BadGateway);
    };
    let info: DownloadInfo = serde_json::from_str(json).map_err(|_| ApiError::BadGateway)?;
    let duration = info.duration.ceil();
    let filename = format!("{youtube_id}.m4a");
    if info.id != youtube_id
        || !(1.0..=f64::from(i32::MAX)).contains(&duration)
        || Path::new(filepath).file_name() != Some(filename.as_ref())
    {
        return Err(ApiError::BadGateway);
    }

    let path = directory.0.join(&filename);
    let file = match fs::symlink_metadata(&path) {
        Ok(file) => file,
        Err(error) if error.kind() == ErrorKind::NotFound => return Err(ApiError::BadGateway),
        Err(error) => return Err(ApiError::internal(error)),
    };
    if !file.is_file() || file.len() == 0 {
        return Err(ApiError::BadGateway);
    }

    let thumbnail = extract_thumbnail(&path).map_err(ApiError::internal)?;
    Ok(DownloadedTrack {
        directory,
        music_root,
        info,
        duration: duration as i32,
        thumbnail,
    })
}

fn extract_thumbnail(path: &Path) -> io::Result<Option<Vec<u8>>> {
    let output = Command::new("ffmpeg")
        .args(["-nostdin", "-v", "error", "-i"])
        .arg(path)
        .args([
            "-map",
            "0:v:disp:attached_pic?",
            "-an",
            "-sn",
            "-dn",
            "-frames:v",
            "1",
            "-vf",
            "scale=128:128:force_original_aspect_ratio=increase,crop=128:128,setsar=1",
            "-c:v",
            "mjpeg",
            "-q:v",
            "3",
            "-f",
            "image2pipe",
            "pipe:1",
        ])
        .output()?;
    if !output.status.success() {
        eprintln!(
            "Could not extract track thumbnail: {}",
            String::from_utf8_lossy(&output.stderr)
        );
        return Ok(None);
    }
    Ok((!output.stdout.is_empty()).then_some(output.stdout))
}

async fn store_track(pool: &PgPool, download: DownloadedTrack) -> ApiResult<Track> {
    let filename = format!("{}.m4a", download.info.id);
    let path = download.music_root.join(&filename);
    let mut transaction = pool.begin().await?;
    let track = music_repository::create_track(
        &mut transaction,
        &NewTrack {
            youtube_id: &download.info.id,
            title: &download.info.title,
            duration: download.duration,
            file_path: &format!("music/{filename}"),
            channel_url: download.info.channel_url.as_deref(),
            channel_name: download.info.channel.as_deref(),
            thumbnail: download.thumbnail.as_deref(),
            upload_date: download.info.upload_date.as_deref(),
            view_count: download.info.view_count,
            like_count: download.info.like_count,
        },
    )
    .await?
    .ok_or(ApiError::Conflict)?;

    match tokio::fs::symlink_metadata(&path).await {
        Ok(_) => return Err(ApiError::Conflict),
        Err(error) if error.kind() == ErrorKind::NotFound => (),
        Err(error) => return Err(ApiError::internal(error)),
    }
    tokio::fs::rename(download.directory.0.join(&filename), &path)
        .await
        .map_err(ApiError::internal)?;
    if let Err(error) = transaction.commit().await {
        // A transport error can leave the outcome unknown. Keep the file in that case.
        if matches!(error, sqlx::Error::Database(_))
            && let Err(cleanup_error) = tokio::fs::remove_file(&path).await
        {
            eprintln!("Could not remove unregistered music file: {cleanup_error}");
        }
        return Err(error.into());
    }
    Ok(track)
}

pub fn track_filename(path: &str) -> Option<&str> {
    path.strip_prefix("music/")
        .filter(|name| file_storage::valid_name(name) && name.ends_with(".m4a"))
}

pub async fn delete_track(pool: &PgPool, entity_id: i32) -> ApiResult<()> {
    let pool = pool.clone();
    // Complete the deletion even if the request is cancelled while the file is staged.
    tokio::spawn(async move {
        let mut transaction = pool.begin().await?;
        let (youtube_id, path) = music_repository::track_file_identity(&mut transaction, entity_id)
            .await?
            .ok_or(ApiError::NotFound)?;
        let filename = track_filename(&path)
            .ok_or_else(|| ApiError::internal(io::Error::other("Invalid track path")))?
            .to_owned();
        music_repository::lock_track_file(&mut transaction, &youtube_id).await?;
        if !entity_repository::delete_entity(&mut *transaction, entity_id, EntityType::Track)
            .await?
        {
            return Err(ApiError::NotFound);
        }

        let staged = tokio::task::spawn_blocking(move || stage_track_deletion(&filename))
            .await
            .map_err(ApiError::internal)?
            .map_err(ApiError::internal)?;
        let result = transaction.commit().await;
        if let Some((directory, filename, staged_name)) = staged {
            tokio::task::spawn_blocking(move || {
                let cleanup = match &result {
                    Ok(()) => directory.remove_file(&staged_name),
                    Err(sqlx::Error::Database(_)) => {
                        directory.rename(&staged_name, &directory, &filename)
                    }
                    Err(_) => {
                        eprintln!(
                            "Track deletion commit unconfirmed. Audio retained as {staged_name}."
                        );
                        Ok(())
                    }
                };
                if let Err(error) = cleanup {
                    eprintln!("Could not finalize track file {staged_name}: {error}");
                }
                result
            })
            .await
            .map_err(ApiError::internal)??;
        } else {
            result?;
        }
        Ok(())
    })
    .await
    .map_err(ApiError::internal)?
}

fn stage_track_deletion(filename: &str) -> io::Result<Option<(cap_std::fs::Dir, String, String)>> {
    let root = file_storage::open_app_data()?;
    let directory = match file_storage::open_directory(&root, "music") {
        Ok(directory) => directory,
        Err(error) if error.kind() == ErrorKind::NotFound => return Ok(None),
        Err(error) => return Err(error),
    };
    match file_storage::entry_metadata(&directory, filename) {
        Ok(metadata) if metadata.is_file() => (),
        Ok(_) => return Err(io::Error::other("Track path is not a file")),
        Err(error) if error.kind() == ErrorKind::NotFound => return Ok(None),
        Err(error) => return Err(error),
    }
    loop {
        let staged_name = temporary_name(".delete-", ".m4a");
        match file_storage::rename(&directory, filename, &staged_name) {
            Ok(()) => return Ok(Some((directory, filename.to_owned(), staged_name))),
            Err(error) if error.kind() == ErrorKind::AlreadyExists => continue,
            Err(error) => return Err(error),
        }
    }
}
