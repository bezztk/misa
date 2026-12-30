use std::collections::{BTreeMap, BTreeSet};
use std::ffi::OsString;
use std::fs::{self, File};
use std::io::{self, Read};
use std::path::{Path, PathBuf};

use sqlx::{Connection, PgConnection};

use crate::api::error::ApiError;
use crate::models::media_asset::NewMediaAsset;
use crate::repositories::{dance_repository as dances, media_asset_repository as assets};
use crate::services::{file_storage::StagingDirectory, media_asset_service as media};

const USAGE: &str = "Aufruf: backend import-dance <Ordner> [--check]";
const IMPORT_LOCK: i64 = i64::from_be_bytes(*b"MISADANC");
const PENDING_FILE: &str = "pending.json";
const CAMERAS: [&str; 2] = ["c01", "c02"];
const STANDARD_BPM: [i32; 6] = [80, 90, 100, 110, 120, 130];
const HOUSE_BPM: [i32; 6] = [110, 115, 120, 125, 130, 135];

type ImportResult<T> = Result<T, Box<dyn std::error::Error>>;

#[derive(PartialEq, Eq, PartialOrd, Ord)]
struct RecordingKey {
    genre: String,
    dance_type: String,
    choreography: String,
    dancer: String,
    music: String,
    bpm: i32,
}

struct VideoFile {
    camera: String,
    filename: String,
}

struct PreparedVideo {
    camera_id: i32,
    staging: StagingDirectory,
    asset: NewMediaAsset,
}

struct ImportFolder {
    source: PathBuf,
    workspace: PathBuf,
    cameras: BTreeMap<String, i32>,
    check: bool,
}

#[derive(Default)]
struct Counts {
    new: usize,
    existing: usize,
    errors: usize,
}

pub async fn run(args: Vec<OsString>) -> ImportResult<()> {
    let (source, check) = match args.as_slice() {
        [help] if help == "--help" || help == "-h" => {
            println!("{USAGE}");
            println!("--check prüft den Ordner ohne Import.");
            return Ok(());
        }
        [folder] if folder != "--check" => (PathBuf::from(folder), false),
        [folder, flag] if flag == "--check" => (PathBuf::from(folder), true),
        _ => return Err(USAGE.into()),
    };

    let mut counts = Counts::default();
    let recordings = scan(&source, &mut counts)?;
    if recordings.is_empty() {
        return Err("Keine gültigen AIST-MP4-Dateien im Ordner gefunden.".into());
    }

    let pool = crate::database::connect().await?;
    let mut connection = pool.acquire().await?.detach();
    let root = media::root().map_err(media_error)?;
    let workspace = root.join(".dance-import");
    let _file_lock = if check {
        None
    } else {
        fs::create_dir_all(&root)?;
        let lock = File::options()
            .read(true)
            .write(true)
            .create(true)
            .truncate(false)
            .open(root.join(".dance-import.lock"))?;
        lock.try_lock()
            .map_err(|error| io::Error::other(format!("Importsperre: {error}")))?;
        // Wait for PostgreSQL to finish any transaction from an interrupted import.
        sqlx::query("SELECT pg_advisory_lock($1)")
            .bind(IMPORT_LOCK)
            .execute(&mut connection)
            .await?;
        recover_publication(&mut connection, &workspace).await?;
        Some(lock)
    };
    let folder = ImportFolder {
        source,
        workspace,
        cameras: dances::cameras(&mut connection)
            .await?
            .into_iter()
            .collect(),
        check,
    };
    if !CAMERAS
        .iter()
        .all(|code| folder.cameras.contains_key(*code))
    {
        return Err("Kamerastammdaten c01 und c02 fehlen.".into());
    }

    for (key, videos) in recordings {
        match process_recording(&mut connection, &folder, &key, &videos).await {
            Ok(new) => {
                counts.new += new;
                counts.existing += videos.len() - new;
                if new > 0 {
                    let status = if check { "bereit" } else { "importiert" };
                    println!("{}: {new} {status}, {} BPM", videos[0].filename, key.bpm);
                }
            }
            Err(error) => {
                counts.errors += 1;
                eprintln!("{}: {error}", videos[0].filename);
                if !check {
                    recover_publication(&mut connection, &folder.workspace).await?;
                }
            }
        }
    }
    if !check {
        recover_publication(&mut connection, &folder.workspace).await?;
    }

    let status = if check { "bereit" } else { "importiert" };
    println!(
        "{} {status}, {} bereits vorhanden, {} Fehler.",
        counts.new, counts.existing, counts.errors
    );
    if counts.errors > 0 {
        return Err("Importordner enthält Fehler. Details stehen oben.".into());
    }
    Ok(())
}

fn scan(
    source: &Path,
    counts: &mut Counts,
) -> ImportResult<BTreeMap<RecordingKey, Vec<VideoFile>>> {
    let mut recordings = BTreeMap::<_, Vec<_>>::new();
    for entry in fs::read_dir(source)? {
        let entry = entry?;
        let path = entry.path();
        if !path
            .extension()
            .is_some_and(|ext| ext.eq_ignore_ascii_case("mp4"))
            || !entry.file_type()?.is_file()
        {
            continue;
        }
        let filename = entry.file_name();
        let parsed = path
            .file_stem()
            .and_then(|stem| stem.to_str())
            .and_then(parse);
        match (parsed, filename.into_string()) {
            (Some((key, camera)), Ok(filename)) => {
                recordings.entry(key).or_default().push(VideoFile {
                    camera: camera.to_owned(),
                    filename,
                });
            }
            _ => {
                counts.errors += 1;
                eprintln!("Ungültiger AIST-Dateiname: {}", path.display());
            }
        }
    }
    Ok(recordings)
}

fn parse(stem: &str) -> Option<(RecordingKey, &str)> {
    let parts: Vec<_> = stem.split('_').collect();
    let &[genre, dance_type, camera, dancer, music, choreography] = parts.as_slice() else {
        return None;
    };
    if !matches!(dance_type, "sBM" | "sFM")
        || !CAMERAS.contains(&camera)
        || !matches!(code_number(dancer, "d"), Some(1..=35))
        || !matches!(code_number(choreography, "ch"), Some(1..=99))
    {
        return None;
    }

    let [_, _, _, index @ b'0'..=b'5'] = music.as_bytes() else {
        return None;
    };
    let tempos = match music.get(..3)? {
        "mHO" => HOUSE_BPM,
        "mBR" | "mPO" | "mLO" | "mMH" | "mLH" | "mWA" | "mKR" | "mJS" | "mJB" => STANDARD_BPM,
        _ => return None,
    };
    Some((
        RecordingKey {
            genre: genre.to_owned(),
            dance_type: dance_type.to_owned(),
            choreography: choreography.to_owned(),
            dancer: dancer.to_owned(),
            music: music.to_owned(),
            bpm: tempos[usize::from(index - b'0')],
        },
        camera,
    ))
}

fn code_number(code: &str, prefix: &str) -> Option<u8> {
    let [tens @ b'0'..=b'9', units @ b'0'..=b'9'] = code.strip_prefix(prefix)?.as_bytes() else {
        return None;
    };
    Some((tens - b'0') * 10 + units - b'0')
}

async fn process_recording(
    connection: &mut PgConnection,
    folder: &ImportFolder,
    key: &RecordingKey,
    videos: &[VideoFile],
) -> ImportResult<usize> {
    let mut cameras = BTreeSet::new();
    for video in videos {
        if !cameras.insert(video.camera.as_str()) {
            return Err(format!("Mehrere Dateien für Kameraplatz {}.", video.camera).into());
        }
    }
    let catalog = dances::catalog_entry(connection, &key.genre, &key.dance_type, &key.choreography)
        .await?
        .ok_or_else(|| {
            format!(
                "Unbekanntes Genre oder unbekannter Tanztyp: {}/{}.",
                key.genre, key.dance_type
            )
        })?;
    if key.dance_type == "sBM" && catalog.dance_entity_id.is_none() {
        return Err(format!(
            "Basic-Tanz {}/{} fehlt im Katalog.",
            key.genre, key.choreography
        )
        .into());
    }
    let recording_id = match catalog.dance_entity_id {
        Some(entity_id) => {
            dances::find_recording(connection, entity_id, &key.dancer, &key.music).await?
        }
        None => None,
    };
    let existing = match recording_id {
        Some(id) => dances::recording_videos(connection, id).await?,
        None => Vec::new(),
    };

    let mut new = Vec::new();
    for video in videos {
        let camera_id = folder.cameras[&video.camera];
        if let Some(asset) = existing.iter().find(|asset| asset.camera_id == camera_id) {
            let stored =
                media::path(asset.storage_key, "video", &asset.filename).map_err(media_error)?;
            if !same_content(&folder.source.join(&video.filename), &stored)? {
                return Err(format!(
                    "Kameraplatz {} enthält bereits eine andere Datei.",
                    video.camera
                )
                .into());
            }
        } else {
            new.push((camera_id, video));
        }
    }
    if folder.check {
        for (_, video) in &new {
            media::check_video(&folder.source, &video.filename)
                .map_err(|error| format!("{}: {}", video.filename, media_error(error)))?;
        }
    } else if !new.is_empty() {
        let mut prepared = Vec::new();
        for (camera_id, video) in &new {
            let staging = StagingDirectory::new(&folder.workspace)?;
            fs::copy(
                folder.source.join(&video.filename),
                staging.path().join(media::ORIGINAL),
            )?;
            let asset = media::prepare_video(staging.path(), video.filename.clone())
                .map_err(|error| format!("{}: {}", video.filename, media_error(error)))?;
            prepared.push(PreparedVideo {
                camera_id: *camera_id,
                staging,
                asset,
            });
        }
        publish_recording(
            connection,
            &folder.workspace,
            key,
            catalog,
            recording_id,
            prepared,
        )
        .await?;
    }
    Ok(new.len())
}

async fn publish_recording(
    connection: &mut PgConnection,
    workspace: &Path,
    key: &RecordingKey,
    catalog: dances::CatalogEntry,
    recording_id: Option<i32>,
    prepared: Vec<PreparedVideo>,
) -> ImportResult<()> {
    let mut tx = connection.begin().await?;
    let entity_id = match catalog.dance_entity_id {
        Some(id) => id,
        None => {
            dances::insert_dance(
                &mut tx,
                &catalog,
                &key.choreography,
                &format!("Advanced {}", key.choreography),
            )
            .await?
        }
    };
    let recording_id = match recording_id {
        Some(id) => id,
        None => {
            dances::insert_recording(&mut tx, entity_id, &key.dancer, &key.music, key.bpm).await?
        }
    };

    let mut publication = Vec::new();
    for video in prepared {
        let (id, storage_key) = assets::insert(&mut *tx, &video.asset, None).await?;
        dances::insert_video(&mut tx, recording_id, video.camera_id, id).await?;
        let destination = media::path(storage_key, video.asset.media_type, &video.asset.filename)
            .map_err(media_error)?;
        match fs::symlink_metadata(&destination) {
            Err(error) if error.kind() == io::ErrorKind::NotFound => (),
            Err(error) => return Err(error.into()),
            Ok(_) => {
                return Err(format!("Datei ist bereits belegt: {}", destination.display()).into());
            }
        }
        publication.push((storage_key, destination, video));
    }

    // Record the storage keys before moving files into their final locations.
    let storage_keys: Vec<_> = publication.iter().map(|(key, _, _)| *key).collect();
    let temporary = workspace.join("pending.tmp");
    {
        let marker = File::create_new(&temporary)?;
        serde_json::to_writer(&marker, &storage_keys)?;
        marker.sync_all()?;
    }
    let pending = workspace.join(PENDING_FILE);
    fs::rename(temporary, &pending)?;
    for (_, destination, video) in &publication {
        media::publish_file(&video.staging, &video.asset, destination)
            .await
            .map_err(media_error)?;
    }
    tx.commit().await?;
    fs::remove_file(pending)?;
    Ok(())
}

async fn recover_publication(connection: &mut PgConnection, workspace: &Path) -> ImportResult<()> {
    match File::open(workspace.join(PENDING_FILE)) {
        Ok(file) => {
            let storage_keys: Vec<i32> = serde_json::from_reader(file)?;
            let committed: Vec<i32> = sqlx::query_scalar(
                "SELECT storage_key FROM media_assets WHERE storage_key = ANY($1)",
            )
            .bind(&storage_keys)
            .fetch_all(connection)
            .await?;
            for key in storage_keys
                .into_iter()
                .filter(|key| !committed.contains(key))
            {
                let path = media::path(key, "video", "dance.mp4").map_err(media_error)?;
                match fs::remove_file(path) {
                    Ok(()) => (),
                    Err(error) if error.kind() == io::ErrorKind::NotFound => (),
                    Err(error) => return Err(error.into()),
                }
            }
        }
        Err(error) if error.kind() == io::ErrorKind::NotFound => (),
        Err(error) => return Err(error.into()),
    }
    match fs::remove_dir_all(workspace) {
        Ok(()) => Ok(()),
        Err(error) if error.kind() == io::ErrorKind::NotFound => Ok(()),
        Err(error) => Err(error.into()),
    }
}

fn same_content(source: &Path, stored: &Path) -> io::Result<bool> {
    let mut source = File::open(source)?;
    let mut stored = File::open(stored)?;
    let mut remaining = source.metadata()?.len();
    if remaining != stored.metadata()?.len() {
        return Ok(false);
    }
    let mut source_buffer = [0; 64 * 1024];
    let mut stored_buffer = [0; 64 * 1024];
    while remaining > 0 {
        let size = remaining.min(source_buffer.len() as u64) as usize;
        source.read_exact(&mut source_buffer[..size])?;
        stored.read_exact(&mut stored_buffer[..size])?;
        if source_buffer[..size] != stored_buffer[..size] {
            return Ok(false);
        }
        remaining -= size as u64;
    }
    Ok(true)
}

fn media_error(error: ApiError) -> io::Error {
    match error {
        ApiError::Internal(error) => io::Error::other(error),
        ApiError::BadRequest => io::Error::new(io::ErrorKind::InvalidData, "Ungültige Videodatei"),
        error => io::Error::other(format!("{error:?}")),
    }
}
