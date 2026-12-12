use std::collections::HashMap;
use std::io::ErrorKind;
use std::sync::{LazyLock, Mutex};

use sqlx::PgPool;
use tokio::fs;
use tokio::sync::{Semaphore, watch};

use crate::api::error::{ApiError, ApiResult};
use crate::repositories::dance_repository;
use crate::services::{file_storage, media_asset_service};

static JOBS: LazyLock<Mutex<HashMap<i32, watch::Receiver<bool>>>> =
    LazyLock::new(|| Mutex::new(HashMap::new()));
static WORKERS: Semaphore = Semaphore::const_new(2);
const DIRECTORY: &str = "dance-thumbnails";

pub fn start(pool: &PgPool, entity_id: i32) -> watch::Receiver<bool> {
    let mut jobs = JOBS.lock().unwrap();
    if let Some(job) = jobs.get(&entity_id) {
        return job.clone();
    }
    let (finished, job) = watch::channel(false);
    jobs.insert(entity_id, job.clone());
    let pool = pool.clone();
    tokio::spawn(async move {
        let result = generate(&pool, entity_id).await;
        if let Err(error) = &result {
            eprintln!("Dance thumbnail generation failed for {entity_id}: {error:?}");
        }
        let mut jobs = JOBS.lock().unwrap();
        finished.send_replace(result.is_ok_and(|ready| ready));
        jobs.remove(&entity_id);
    });
    job
}

pub async fn read(pool: &PgPool, entity_id: i32) -> ApiResult<Option<Vec<u8>>> {
    let Some(path) = dance_repository::thumbnail_path(pool, entity_id).await? else {
        return Ok(None);
    };
    let root = file_storage::app_data_path().map_err(ApiError::internal)?;
    match fs::read(root.join(path)).await {
        Ok(bytes) => Ok(Some(bytes)),
        Err(error) if error.kind() == ErrorKind::NotFound => Ok(None),
        Err(error) => Err(ApiError::internal(error)),
    }
}

async fn generate(pool: &PgPool, entity_id: i32) -> ApiResult<bool> {
    let _worker = WORKERS.acquire().await.map_err(ApiError::internal)?;
    if read(pool, entity_id).await?.is_some() {
        return Ok(true);
    }
    let Some(source) = dance_repository::thumbnail_source(pool, entity_id).await? else {
        return Ok(false);
    };
    let bytes = tokio::task::spawn_blocking(move || {
        media_asset_service::dance_thumbnail(source.asset_id, &source.filename, source.duration_ms)
    })
    .await
    .map_err(ApiError::internal)??;

    let root = file_storage::app_data_path().map_err(ApiError::internal)?;
    let path = format!("{DIRECTORY}/{entity_id}.webp");
    let staging =
        file_storage::StagingDirectory::new(&root.join(DIRECTORY)).map_err(ApiError::internal)?;
    let temporary = staging.path().join("thumbnail.webp");
    fs::write(&temporary, bytes)
        .await
        .map_err(ApiError::internal)?;
    let destination = root.join(&path);
    fs::rename(temporary, &destination)
        .await
        .map_err(ApiError::internal)?;
    let result = dance_repository::set_thumbnail_path(pool, entity_id, &path).await;
    if !matches!(result, Ok(true)) {
        let _ = fs::remove_file(destination).await;
    }
    Ok(result?)
}
