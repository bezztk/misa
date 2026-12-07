use chrono::{DateTime, NaiveDateTime, Utc};
use serde::Serialize;

#[derive(Serialize, sqlx::FromRow)]
pub struct MediaAsset {
    pub id: i32,
    pub album_id: Option<i32>,
    pub filename: String,
    pub mime_type: String,
    pub size_bytes: i64,
    pub width: i32,
    pub height: i32,
    pub duration_ms: Option<i64>,
    pub captured_at: Option<NaiveDateTime>,
    pub added_at: DateTime<Utc>,
    pub is_favorite: bool,
}

pub struct NewMediaAsset {
    pub filename: String,
    pub mime_type: &'static str,
    pub size_bytes: i64,
    pub width: i32,
    pub height: i32,
    pub duration_ms: Option<i64>,
    pub captured_at: Option<NaiveDateTime>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct MediaAlbum {
    pub id: i32,
    pub name: String,
}

pub enum AssetFilter {
    All,
    Favorites,
    Unassigned,
    Album(i32),
}
