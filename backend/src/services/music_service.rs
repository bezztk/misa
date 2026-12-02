use std::fs;
use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use reqwest::Url;
use serde::Deserialize;
use serde_json::{Map, Value};
use sqlx::PgPool;
use uuid::Uuid;

use crate::api::error::{ApiError, ApiResult};
use crate::models::music::Track;
use crate::repositories::music_repository;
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

impl DownloadDirectory {
    fn new(music_root: &Path) -> io::Result<Self> {
        fs::create_dir_all(music_root)?;
        let path = music_root.join(format!(".import-{}", Uuid::new_v4()));
        fs::create_dir(&path)?;
        Ok(Self(path))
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
    youtube_id: String,
    title: String,
    duration: i32,
    metadata: Value,
}

#[derive(Deserialize)]
struct DownloadInfo {
    id: String,
    title: String,
    duration: f64,
    #[serde(flatten)]
    metadata: Map<String, Value>,
}

const METADATA_OUTPUT: &str = concat!(
    "after_move:%(.{id,title,duration,artist,artists,album,album_artist,album_artists,",
    "track,track_number,disc_number,genre,genres,composer,composers,uploader,uploader_id,",
    "channel,channel_id,description,release_date,release_year,upload_date})j",
);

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

    let file = match fs::symlink_metadata(directory.0.join(&filename)) {
        Ok(file) => file,
        Err(error) if error.kind() == ErrorKind::NotFound => return Err(ApiError::BadGateway),
        Err(error) => return Err(ApiError::internal(error)),
    };
    if !file.is_file() || file.len() == 0 {
        return Err(ApiError::BadGateway);
    }

    Ok(DownloadedTrack {
        directory,
        music_root,
        youtube_id,
        title: info.title,
        duration: duration as i32,
        metadata: Value::Object(info.metadata),
    })
}

async fn store_track(pool: &PgPool, download: DownloadedTrack) -> ApiResult<Track> {
    let filename = format!("{}.m4a", download.youtube_id);
    let path = download.music_root.join(&filename);
    let mut transaction = pool.begin().await?;
    let track = music_repository::create_track(
        &mut transaction,
        &download.youtube_id,
        &download.title,
        download.duration,
        &format!("music/{filename}"),
        &download.metadata,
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
