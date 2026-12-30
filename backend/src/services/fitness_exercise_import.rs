use std::collections::{BTreeMap, BTreeSet};
use std::ffi::OsString;
use std::fs::{self, File};
use std::io::{self, BufReader};
use std::path::{Path, PathBuf};

use cap_std::{ambient_authority, fs::Dir};
use image::ImageFormat;
use serde::Deserialize;
use sqlx::{Connection, PgConnection};

use crate::api::error::ApiError;
use crate::models::media_asset::{FITNESS_EXERCISES_ALBUM, NewMediaAsset};
use crate::repositories::fitness_exercise_repository::{
    self as exercises, Lookup, NewFitnessExercise,
};
use crate::repositories::media_asset_repository as assets;
use crate::services::file_storage::{self, StagingDirectory};
use crate::services::media_asset_service as media;

const USAGE: &str = "Aufruf: backend import-fitness-exercises <JSON-Datei im data-Ordner>";
const IMPORT_LOCK: i64 = i64::from_be_bytes(*b"MISAFITN");
const PENDING_FILE: &str = "pending.json";
const ATTRIBUTION: &str = "© Gym visual — https://gymvisual.com/";

type ImportResult<T> = Result<T, Box<dyn std::error::Error>>;

#[derive(Deserialize)]
struct Exercise {
    name: String,
    body_part: String,
    equipment: String,
    target: String,
    muscle_group: String,
    secondary_muscles: Vec<String>,
    instruction_steps: Vec<String>,
    image: String,
    gif_url: String,
    media_id: String,
}

struct LookupIds {
    body_parts: BTreeMap<String, i32>,
    equipment: BTreeMap<String, i32>,
    muscles: BTreeMap<String, i32>,
}

struct ImportFolder {
    source: Dir,
    workspace: PathBuf,
    album_id: i32,
    lookups: LookupIds,
}

pub async fn run(args: Vec<OsString>) -> ImportResult<()> {
    let path = match args.as_slice() {
        [help] if help == "--help" || help == "-h" => {
            println!("{USAGE}");
            return Ok(());
        }
        [path] => fs::canonicalize(path)
            .map_err(|error| format!("JSON-Datei {}: {error}", Path::new(path).display()))?,
        _ => return Err(USAGE.into()),
    };
    let dataset_root = path
        .ancestors()
        .nth(2)
        .ok_or("Der Datensatzordner fehlt.")?;
    let source = Dir::open_ambient_dir(dataset_root, ambient_authority())?;
    let records: Vec<Exercise> = serde_json::from_reader(BufReader::new(File::open(&path)?))
        .map_err(|error| format!("JSON-Datei {}: {error}", path.display()))?;
    let total = records.len();
    println!("{total} Fitnessübungen aus {} eingelesen.", path.display());

    let pool = crate::database::connect().await?;
    let mut connection = pool.acquire().await?.detach();
    sqlx::query("SELECT pg_advisory_lock($1)")
        .bind(IMPORT_LOCK)
        .execute(&mut connection)
        .await?;
    let workspace = media::root().map_err(media_error)?.join(".fitness-import");
    recover_publication(&mut connection, &workspace).await?;
    let folder = ImportFolder {
        source,
        workspace,
        album_id: assets::system_album_id(&mut connection, FITNESS_EXERCISES_ALBUM).await?,
        lookups: load_lookups(&mut connection, &records).await?,
    };

    let (mut imported, mut skipped, mut failed) = (0, 0, 0);
    for (index, record) in records.iter().enumerate() {
        match import_exercise(&mut connection, &folder, record).await {
            Ok(true) => imported += 1,
            Ok(false) => skipped += 1,
            Err(error) => {
                failed += 1;
                eprintln!("{} ({}): {error}", record.name, record.media_id);
                recover_publication(&mut connection, &folder.workspace).await?;
            }
        }
        let processed = index + 1;
        if processed % 50 == 0 || processed == total {
            println!(
                "{processed}/{total}: {imported} importiert, {skipped} bereits vorhanden, {failed} fehlerhaft."
            );
        }
    }

    if failed > 0 {
        return Err(format!("{failed} Fitnessübungen konnten nicht importiert werden.").into());
    }
    Ok(())
}

async fn load_lookups(
    connection: &mut PgConnection,
    records: &[Exercise],
) -> ImportResult<LookupIds> {
    let body_parts: BTreeSet<_> = records
        .iter()
        .map(|record| record.body_part.as_str())
        .collect();
    let equipment: BTreeSet<_> = records
        .iter()
        .map(|record| record.equipment.as_str())
        .collect();
    let mut muscles = BTreeSet::new();
    for record in records {
        muscles.insert(record.target.as_str());
        muscles.insert(record.muscle_group.as_str());
        muscles.extend(record.secondary_muscles.iter().map(String::as_str));
    }

    let mut tx = connection.begin().await?;
    let lookups = LookupIds {
        body_parts: exercises::upsert_lookup(
            &mut tx,
            Lookup::BodyParts,
            &body_parts.into_iter().collect::<Vec<_>>(),
        )
        .await?,
        equipment: exercises::upsert_lookup(
            &mut tx,
            Lookup::Equipment,
            &equipment.into_iter().collect::<Vec<_>>(),
        )
        .await?,
        muscles: exercises::upsert_lookup(
            &mut tx,
            Lookup::Muscles,
            &muscles.into_iter().collect::<Vec<_>>(),
        )
        .await?,
    };
    tx.commit().await?;
    Ok(lookups)
}

async fn import_exercise(
    connection: &mut PgConnection,
    folder: &ImportFolder,
    record: &Exercise,
) -> ImportResult<bool> {
    if exercises::exists(connection, &record.media_id).await? {
        return Ok(false);
    }

    let (image_stage, image) = stage_media(folder, record, &record.image, ImageFormat::Jpeg)?;
    let (gif_stage, gif) = stage_media(folder, record, &record.gif_url, ImageFormat::Gif)?;
    let mut tx = connection.begin().await?;
    let (image_id, image_key) = assets::insert(&mut *tx, &image, Some(folder.album_id)).await?;
    let (gif_id, gif_key) = assets::insert(&mut *tx, &gif, Some(folder.album_id)).await?;
    let secondary_muscle_ids: Vec<_> = record
        .secondary_muscles
        .iter()
        .map(|name| folder.lookups.muscles[name])
        .collect();
    exercises::insert(
        &mut tx,
        NewFitnessExercise {
            name: &record.name,
            body_part_id: folder.lookups.body_parts[&record.body_part],
            equipment_id: folder.lookups.equipment[&record.equipment],
            target_id: folder.lookups.muscles[&record.target],
            muscle_group_id: folder.lookups.muscles[&record.muscle_group],
            secondary_muscle_ids: &secondary_muscle_ids,
            instruction_steps: &record.instruction_steps,
            image_media_asset_id: image_id,
            gif_media_asset_id: gif_id,
            media_id: &record.media_id,
        },
    )
    .await?;

    let image_path =
        media::path(image_key, image.media_type, &image.filename).map_err(media_error)?;
    let gif_path = media::path(gif_key, gif.media_type, &gif.filename).map_err(media_error)?;
    for path in [&image_path, &gif_path] {
        match fs::symlink_metadata(path) {
            Err(error) if error.kind() == io::ErrorKind::NotFound => (),
            Err(error) => return Err(error.into()),
            Ok(_) => return Err(format!("Datei ist bereits belegt: {}", path.display()).into()),
        }
    }

    // Keep the storage keys on disk until the outcome of the transaction is known.
    let pending = folder.workspace.join(PENDING_FILE);
    let temporary = folder.workspace.join("pending.tmp");
    {
        let file = File::create_new(&temporary)?;
        serde_json::to_writer(&file, &(image_key, gif_key))?;
        file.sync_all()?;
    }
    fs::rename(temporary, &pending)?;
    for (stage, asset, path) in [(image_stage, image, image_path), (gif_stage, gif, gif_path)] {
        media::publish_file(&stage, &asset, &path)
            .await
            .map_err(media_error)?;
    }
    tx.commit().await?;
    fs::remove_file(pending)?;
    Ok(true)
}

fn stage_media(
    folder: &ImportFolder,
    record: &Exercise,
    relative_path: &str,
    format: ImageFormat,
) -> ImportResult<(StagingDirectory, NewMediaAsset)> {
    let result = (|| {
        let (parent, filename) = file_storage::open_parent(&folder.source, relative_path)?;
        let mut source = file_storage::open_file(&parent, filename)?;
        let stage = StagingDirectory::new(&folder.workspace)?;
        io::copy(
            &mut source,
            &mut File::create(stage.path().join(media::ORIGINAL))?,
        )?;
        let mut asset =
            media::prepare_fitness_media(stage.path(), filename, format).map_err(media_error)?;
        asset.metadata.title = Some(format!("{} · {ATTRIBUTION}", record.name));
        asset.metadata.source_url = Some("https://gymvisual.com/".into());
        Ok::<_, io::Error>((stage, asset))
    })();
    result.map_err(|error| format!("{relative_path}: {error}").into())
}

async fn recover_publication(connection: &mut PgConnection, workspace: &Path) -> ImportResult<()> {
    match File::open(workspace.join(PENDING_FILE)) {
        Ok(file) => {
            let (image_key, gif_key): (i32, i32) = serde_json::from_reader(file)?;
            let committed: bool = sqlx::query_scalar(
                "SELECT EXISTS (SELECT 1 FROM media_assets WHERE storage_key = $1)",
            )
            .bind(image_key)
            .fetch_one(connection)
            .await?;
            if !committed {
                for (key, filename) in [(image_key, "exercise.jpg"), (gif_key, "exercise.gif")] {
                    let path = media::path(key, "image", filename).map_err(media_error)?;
                    match fs::remove_file(path) {
                        Ok(()) => (),
                        Err(error) if error.kind() == io::ErrorKind::NotFound => (),
                        Err(error) => return Err(error.into()),
                    }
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

fn media_error(error: ApiError) -> io::Error {
    match error {
        ApiError::Internal(error) => io::Error::other(error),
        ApiError::BadRequest => io::Error::new(io::ErrorKind::InvalidData, "Ungültige Bilddatei"),
        error => io::Error::other(format!("{error:?}")),
    }
}
