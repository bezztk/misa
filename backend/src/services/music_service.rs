use std::fs;
use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use axum::extract::Multipart;
use reqwest::Url;
use serde::Deserialize;
use sqlx::PgPool;
use tokio::io::AsyncWriteExt;

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::music::{NewTrack, Track};
use crate::repositories::{entity_repository, music_repository};
use crate::services::file_storage::{self, StagingDirectory, temporary_name};

pub async fn import_track(pool: &PgPool, url: &str, use_firefox_cookies: bool) -> ApiResult<Track> {
    let youtube_id = youtube_id(url).ok_or(ApiError::BadRequest)?;
    if music_repository::track_exists(pool, &youtube_id).await? {
        return Err(ApiError::Conflict);
    }

    let download =
        tokio::task::spawn_blocking(move || download_track(youtube_id, use_firefox_cookies))
            .await
            .map_err(ApiError::internal)??;

    publish_track(pool, download).await
}

pub async fn import_local_track(pool: &PgPool, mut multipart: Multipart) -> ApiResult<Track> {
    let mut metadata = multipart
        .next_field()
        .await
        .map_err(|_| ApiError::BadRequest)?
        .filter(|field| field.name() == Some("metadata"))
        .ok_or(ApiError::BadRequest)?;
    let mut json = Vec::new();
    while let Some(chunk) = metadata.chunk().await.map_err(|_| ApiError::BadRequest)? {
        if json.len() + chunk.len() > 64 * 1024 {
            return Err(ApiError::BadRequest);
        }
        json.extend_from_slice(&chunk);
    }
    drop(metadata);
    let mut info: TrackImportInfo =
        serde_json::from_slice(&json).map_err(|_| ApiError::BadRequest)?;
    let duration = info.duration.ceil();
    if !valid_youtube_id(&info.youtube_id)
        || info.title.trim().is_empty()
        || !(1.0..=f64::from(i32::MAX)).contains(&duration)
        || info.view_count.is_some_and(|count| count < 0)
        || info.like_count.is_some_and(|count| count < 0)
    {
        return Err(ApiError::BadRequest);
    }
    if music_repository::track_exists(pool, &info.youtube_id).await? {
        return Err(ApiError::Conflict);
    }

    let mut audio = multipart
        .next_field()
        .await
        .map_err(|_| ApiError::BadRequest)?
        .filter(|field| field.name() == Some("audio"))
        .ok_or(ApiError::BadRequest)?;
    let (music_root, directory) = stage_track()?;
    let path = directory.path().join(format!("{}.m4a", info.youtube_id));
    let mut file = tokio::fs::File::create(&path)
        .await
        .map_err(ApiError::internal)?;
    while let Some(chunk) = audio.chunk().await.map_err(|_| ApiError::BadRequest)? {
        file.write_all(&chunk).await.map_err(ApiError::internal)?;
    }
    file.flush().await.map_err(ApiError::internal)?;
    drop(file);

    let prepared = tokio::task::spawn_blocking(move || {
        validate_local_audio(&path)?;
        let thumbnail = extract_thumbnail(&path).map_err(ApiError::internal)?;
        complete_youtube_metadata(&mut info);
        Ok::<_, ApiError>(PreparedTrack {
            directory,
            music_root,
            info,
            duration: duration as i32,
            thumbnail,
        })
    })
    .await
    .map_err(ApiError::internal)??;
    publish_track(pool, prepared).await
}

async fn publish_track(pool: &PgPool, prepared: PreparedTrack) -> ApiResult<Track> {
    // Let file publication and the transaction finish if the request is cancelled.
    let pool = pool.clone();
    tokio::spawn(async move { store_track(&pool, prepared).await })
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

    valid_youtube_id(&id).then_some(id)
}

fn valid_youtube_id(id: &str) -> bool {
    id.len() == 11
        && id
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_'))
}

struct PreparedTrack {
    directory: StagingDirectory,
    music_root: PathBuf,
    info: TrackImportInfo,
    duration: i32,
    thumbnail: Option<Vec<u8>>,
}

#[derive(Deserialize)]
struct TrackImportInfo {
    #[serde(alias = "id")]
    youtube_id: String,
    title: String,
    original_title: Option<String>,
    duration: f64,
    channel_url: Option<String>,
    #[serde(alias = "channel")]
    channel_name: Option<String>,
    upload_date: Option<String>,
    view_count: Option<i64>,
    like_count: Option<i64>,
}

const METADATA_OUTPUT: &str =
    "after_move:%(.{id,title,duration,channel_url,channel,upload_date,view_count,like_count})j";

fn stage_track() -> ApiResult<(PathBuf, StagingDirectory)> {
    let music_root = file_storage::app_data_path()
        .map_err(ApiError::internal)?
        .join("music");
    let directory = StagingDirectory::new(&music_root).map_err(ApiError::internal)?;
    Ok((music_root, directory))
}

fn download_track(youtube_id: String, use_firefox_cookies: bool) -> ApiResult<PreparedTrack> {
    let (music_root, directory) = stage_track()?;
    let url = format!("https://www.youtube.com/watch?v={youtube_id}");
    let mut command = Command::new("yt-dlp");
    command
        .current_dir(directory.path())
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
        ]);
    if use_firefox_cookies {
        command.args(["--cookies-from-browser", "firefox"]);
    }
    let output = command
        .arg("--")
        .arg(url)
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
    let info: TrackImportInfo = serde_json::from_str(json).map_err(|_| ApiError::BadGateway)?;
    let duration = info.duration.ceil();
    let filename = format!("{youtube_id}.m4a");
    if info.youtube_id != youtube_id
        || !(1.0..=f64::from(i32::MAX)).contains(&duration)
        || Path::new(filepath).file_name() != Some(filename.as_ref())
    {
        return Err(ApiError::BadGateway);
    }

    let path = directory.path().join(&filename);
    let file = match fs::symlink_metadata(&path) {
        Ok(file) => file,
        Err(error) if error.kind() == ErrorKind::NotFound => return Err(ApiError::BadGateway),
        Err(error) => return Err(ApiError::internal(error)),
    };
    if !file.is_file() || file.len() == 0 {
        return Err(ApiError::BadGateway);
    }

    let thumbnail = extract_thumbnail(&path).map_err(ApiError::internal)?;
    Ok(PreparedTrack {
        directory,
        music_root,
        info,
        duration: duration as i32,
        thumbnail,
    })
}

fn validate_local_audio(path: &Path) -> ApiResult<()> {
    let output = Command::new("ffprobe")
        .stdin(Stdio::null())
        .args([
            "-v",
            "error",
            "-f",
            "mov",
            "-protocol_whitelist",
            "file",
            "-select_streams",
            "a:0",
            "-show_entries",
            "stream=codec_type",
            "-of",
            "csv=p=0",
        ])
        .arg(path)
        .output()
        .map_err(ApiError::internal)?;
    if !output.status.success() || String::from_utf8_lossy(&output.stdout).trim() != "audio" {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

#[derive(Deserialize)]
struct YouTubeMetadata {
    upload_date: Option<String>,
    view_count: Option<i64>,
    like_count: Option<i64>,
}

fn complete_youtube_metadata(info: &mut TrackImportInfo) {
    if info
        .upload_date
        .as_ref()
        .is_some_and(|date| date.trim().is_empty())
    {
        info.upload_date = None;
    }
    if info.upload_date.is_some() && info.view_count.is_some() && info.like_count.is_some() {
        return;
    }

    let url = format!("https://www.youtube.com/watch?v={}", info.youtube_id);
    let output = Command::new("yt-dlp")
        .stdin(Stdio::null())
        .args([
            "--ignore-config",
            "--no-cache-dir",
            "--no-playlist",
            "--skip-download",
            "--js-runtimes",
            "node",
            "--socket-timeout",
            "5",
            "--retries",
            "0",
            "--extractor-retries",
            "0",
            "--print",
            "%(.{upload_date,view_count,like_count})j",
            "--",
            &url,
        ])
        .output();
    if let Ok(output) = output
        && output.status.success()
        && let Ok(metadata) = serde_json::from_slice::<YouTubeMetadata>(&output.stdout)
    {
        info.upload_date = info.upload_date.take().or(metadata.upload_date);
        info.view_count = info
            .view_count
            .or(metadata.view_count.filter(|count| *count >= 0));
        info.like_count = info
            .like_count
            .or(metadata.like_count.filter(|count| *count >= 0));
    }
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

async fn store_track(pool: &PgPool, prepared: PreparedTrack) -> ApiResult<Track> {
    let info = &prepared.info;
    let filename = format!("{}.m4a", info.youtube_id);
    let path = prepared.music_root.join(&filename);
    let mut transaction = pool.begin().await?;
    let track = music_repository::create_track(
        &mut transaction,
        &NewTrack {
            youtube_id: &info.youtube_id,
            title: &info.title,
            original_title: info.original_title.as_deref().unwrap_or(&info.title),
            duration: prepared.duration,
            file_path: &format!("music/{filename}"),
            channel_url: info.channel_url.as_deref(),
            channel_name: info.channel_name.as_deref(),
            thumbnail: prepared.thumbnail.as_deref(),
            upload_date: info.upload_date.as_deref(),
            view_count: info.view_count,
            like_count: info.like_count,
        },
    )
    .await?
    .ok_or(ApiError::Conflict)?;

    match tokio::fs::symlink_metadata(&path).await {
        Ok(_) => return Err(ApiError::Conflict),
        Err(error) if error.kind() == ErrorKind::NotFound => (),
        Err(error) => return Err(ApiError::internal(error)),
    }
    tokio::fs::rename(prepared.directory.path().join(&filename), &path)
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
    println!(
        "Track importiert: {}",
        track.title.replace(['\r', '\n'], " ")
    );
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
