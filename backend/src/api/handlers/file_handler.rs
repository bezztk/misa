use std::io::{self, ErrorKind};
use std::sync::{Arc, Mutex};

use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{StatusCode, header};
use axum::response::Response;
use axum::routing::{get, post};
use axum::{Json, Router};
use cap_std::fs::{Dir, Metadata};
use cap_tempfile::TempDir;
use chrono::{DateTime, Utc};
use http_body_util::BodyExt;
use serde::{Deserialize, Serialize};
use tokio::io::AsyncWriteExt;
use tokio_util::io::ReaderStream;

use crate::api::error::{ApiError, ApiResult};
use crate::services::file_storage as storage;

#[derive(Clone, Copy, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
enum Root {
    Sources,
    Media,
    Files,
}

impl Root {
    fn writable(self) -> bool {
        matches!(self, Self::Files)
    }

    fn require_write(self) -> ApiResult<()> {
        if self.writable() {
            Ok(())
        } else {
            Err(ApiError::Forbidden)
        }
    }
}

#[derive(Serialize)]
struct RootInfo {
    id: Root,
    name: &'static str,
    writable: bool,
}

#[derive(Deserialize)]
struct Location {
    root: Root,
    #[serde(default)]
    path: String,
}

#[derive(Serialize)]
struct Entry {
    name: String,
    directory: bool,
    size: Option<u64>,
    modified_at: Option<DateTime<Utc>>,
}

impl Entry {
    fn new(name: String, metadata: Metadata) -> Self {
        let directory = metadata.is_dir();
        Self {
            name,
            directory,
            size: (!directory).then(|| metadata.len()),
            modified_at: metadata.modified().ok().map(|time| time.into_std().into()),
        }
    }
}

#[derive(Deserialize)]
struct CreateEntry {
    location: Location,
    directory: bool,
}

#[derive(Deserialize)]
struct RenameEntry {
    location: Location,
    name: String,
}

#[derive(Deserialize)]
struct TransferEntry {
    source: Location,
    destination: Location,
    moving: bool,
}

struct Explorer {
    app_data: Dir,
    sources: Dir,
    media: Dir,
    files: Dir,
    writes: Mutex<()>,
}

impl Explorer {
    fn root(&self, root: Root) -> &Dir {
        match root {
            Root::Sources => &self.sources,
            Root::Media => &self.media,
            Root::Files => &self.files,
        }
    }

    fn write(&self, operation: impl FnOnce() -> io::Result<()>) -> io::Result<()> {
        let _lock = self
            .writes
            .lock()
            .map_err(|_| io::Error::other("file write lock poisoned"))?;
        operation()
    }
}

pub fn router() -> io::Result<Router> {
    let app_data = storage::open_app_data()?;
    for name in ["sources", "media", "Files"] {
        match app_data.create_dir(name) {
            Ok(()) => (),
            Err(error) if error.kind() == ErrorKind::AlreadyExists => (),
            Err(error) => return Err(error),
        }
    }
    let explorer = Explorer {
        sources: storage::open_directory(&app_data, "sources")?,
        media: storage::open_directory(&app_data, "media")?,
        files: storage::open_directory(&app_data, "Files")?,
        app_data,
        writes: Mutex::new(()),
    };

    Ok(Router::new()
        .route("/files/roots", get(roots))
        .route("/files/entries", get(list))
        .route("/files/metadata", get(metadata))
        .route("/files/content", get(download).put(upload))
        .route("/files/entry", post(create).patch(rename).delete(remove))
        .route("/files/transfer", post(transfer))
        .with_state(Arc::new(explorer)))
}

fn file_error(error: io::Error) -> ApiError {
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

async fn on_disk<T: Send + 'static>(
    operation: impl FnOnce() -> io::Result<T> + Send + 'static,
) -> ApiResult<T> {
    tokio::task::spawn_blocking(operation)
        .await
        .map_err(ApiError::internal)?
        .map_err(file_error)
}

async fn roots() -> Json<[RootInfo; 3]> {
    Json(
        [
            (Root::Sources, "Sources"),
            (Root::Media, "Media"),
            (Root::Files, "Files"),
        ]
        .map(|(id, name)| RootInfo {
            id,
            name,
            writable: id.writable(),
        }),
    )
}

async fn list(
    State(explorer): State<Arc<Explorer>>,
    Query(location): Query<Location>,
) -> ApiResult<Json<Vec<Entry>>> {
    let entries = on_disk(move || {
        let directory = storage::open_directory(explorer.root(location.root), &location.path)?;
        let mut entries: Vec<_> = storage::list(&directory)?
            .into_iter()
            .map(|(name, metadata)| Entry::new(name, metadata))
            .collect();
        entries.sort_by(|a, b| {
            b.directory
                .cmp(&a.directory)
                .then_with(|| a.name.to_lowercase().cmp(&b.name.to_lowercase()))
                .then_with(|| a.name.cmp(&b.name))
        });
        Ok(entries)
    })
    .await?;
    Ok(Json(entries))
}

async fn metadata(
    State(explorer): State<Arc<Explorer>>,
    Query(location): Query<Location>,
) -> ApiResult<Json<Entry>> {
    let entry = on_disk(move || {
        let (parent, name) = storage::open_parent(explorer.root(location.root), &location.path)?;
        Ok(Entry::new(
            name.to_owned(),
            storage::entry_metadata(&parent, name)?,
        ))
    })
    .await?;
    Ok(Json(entry))
}

async fn download(
    State(explorer): State<Arc<Explorer>>,
    Query(location): Query<Location>,
) -> ApiResult<Response> {
    let (file, size) = on_disk(move || {
        let (parent, name) = storage::open_parent(explorer.root(location.root), &location.path)?;
        let file = storage::open_file(&parent, name)?;
        let size = file.metadata()?.len();
        Ok((file.into_std(), size))
    })
    .await?;
    let file = tokio::fs::File::from_std(file);
    Ok(Response::builder()
        .header(header::CONTENT_TYPE, "application/octet-stream")
        .header(header::CONTENT_DISPOSITION, "attachment")
        .header(header::CONTENT_LENGTH, size)
        .body(Body::from_stream(ReaderStream::new(file)))
        .map_err(ApiError::internal)?)
}

async fn upload(
    State(explorer): State<Arc<Explorer>>,
    Query(location): Query<Location>,
    body: Body,
) -> ApiResult<StatusCode> {
    location.root.require_write()?;
    let (staging, file, location) = on_disk({
        let explorer = explorer.clone();
        move || {
            let (parent, name) =
                storage::open_parent(explorer.root(location.root), &location.path)?;
            storage::require_absent(&parent, name)?;
            let staging = TempDir::new_in(&explorer.app_data)?;
            let file = storage::create_file(&staging, "entry")?;
            Ok((staging, file.into_std(), location))
        }
    })
    .await?;
    receive_file(body, tokio::fs::File::from_std(file)).await?;
    on_disk(move || {
        explorer.write(|| {
            let (parent, name) =
                storage::open_parent(explorer.root(location.root), &location.path)?;
            storage::move_entry(&staging, "entry", &parent, name)
        })
    })
    .await?;
    Ok(StatusCode::CREATED)
}

pub(super) async fn receive_file(mut body: Body, mut file: tokio::fs::File) -> ApiResult<()> {
    while let Some(frame) = body.frame().await {
        let frame = frame.map_err(|_| ApiError::BadRequest)?;
        if let Ok(data) = frame.into_data() {
            file.write_all(&data).await.map_err(file_error)?;
        }
    }
    file.flush().await.map_err(file_error)
}

async fn create(
    State(explorer): State<Arc<Explorer>>,
    Json(payload): Json<CreateEntry>,
) -> ApiResult<StatusCode> {
    let location = payload.location;
    location.root.require_write()?;
    on_disk(move || {
        explorer.write(|| {
            let (parent, name) =
                storage::open_parent(explorer.root(location.root), &location.path)?;
            storage::create(&parent, name, payload.directory)
        })
    })
    .await?;
    Ok(StatusCode::CREATED)
}

async fn rename(
    State(explorer): State<Arc<Explorer>>,
    Json(payload): Json<RenameEntry>,
) -> ApiResult<StatusCode> {
    let location = payload.location;
    location.root.require_write()?;
    if !storage::valid_name(&payload.name) {
        return Err(ApiError::BadRequest);
    }
    on_disk(move || {
        explorer.write(|| {
            let (parent, name) =
                storage::open_parent(explorer.root(location.root), &location.path)?;
            storage::rename(&parent, name, &payload.name)
        })
    })
    .await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn remove(
    State(explorer): State<Arc<Explorer>>,
    Query(location): Query<Location>,
) -> ApiResult<StatusCode> {
    location.root.require_write()?;
    on_disk(move || {
        explorer.write(|| {
            let (parent, name) =
                storage::open_parent(explorer.root(location.root), &location.path)?;
            storage::remove(&parent, name)
        })
    })
    .await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn transfer(
    State(explorer): State<Arc<Explorer>>,
    Json(payload): Json<TransferEntry>,
) -> ApiResult<StatusCode> {
    payload.destination.root.require_write()?;
    if payload.moving {
        payload.source.root.require_write()?;
    }
    on_disk(move || {
        explorer.write(|| {
            let (source, name) =
                storage::open_parent(explorer.root(payload.source.root), &payload.source.path)?;
            let (target, new_name) = storage::open_parent(
                explorer.root(payload.destination.root),
                &payload.destination.path,
            )?;
            if payload.moving {
                storage::move_entry(&source, name, &target, new_name)
            } else {
                storage::copy(&source, name, &target, new_name, &explorer.app_data)
            }
        })
    })
    .await?;
    Ok(StatusCode::NO_CONTENT)
}
