use std::collections::HashMap;

use base64::{Engine as _, engine::general_purpose::STANDARD};
use chrono::{DateTime, NaiveDateTime, Utc};
use serde::{Deserialize, Serialize, Serializer};

use crate::models::artwork::ArtworkFields;

pub const ICONS_ALBUM: &str = "icons";
pub const PRODUCTS_ALBUM: &str = "products";
pub const FITNESS_EXERCISES_ALBUM: &str = "fitness_exercises";

pub enum UploadTarget {
    Gallery(Option<i32>),
    BodyProgress,
    Icon,
    Product(i32),
    Artwork(ArtworkFields),
}

#[derive(Debug, Deserialize)]
pub struct IconAppearance {
    pub icon_id: Option<i32>,
    pub icon_color: Option<String>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct MediaAsset {
    pub id: i32,
    #[serde(skip)]
    pub storage_key: i32,
    pub media_type: String,
    pub album_id: Option<i32>,
    pub filename: String,
    pub title: Option<String>,
    pub source_url: Option<String>,
    pub mime_type: String,
    pub size_bytes: i64,
    pub width: i32,
    pub height: i32,
    pub duration_ms: Option<i64>,
    pub captured_at: Option<NaiveDateTime>,
    pub added_at: DateTime<Utc>,
    pub progress_at: NaiveDateTime,
    pub is_favorite: bool,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub artwork_title: Option<String>,
    #[serde(
        skip_serializing_if = "Option::is_none",
        serialize_with = "serialize_icon"
    )]
    #[sqlx(skip)]
    pub icon: Option<Vec<u8>>,
}

fn serialize_icon<S: Serializer>(data: &Option<Vec<u8>>, serializer: S) -> Result<S::Ok, S::Error> {
    match data {
        Some(bytes) => serializer.serialize_str(&STANDARD.encode(bytes)),
        None => serializer.serialize_none(),
    }
}

pub struct NewMediaAsset {
    pub media_type: &'static str,
    pub filename: String,
    pub mime_type: &'static str,
    pub size_bytes: i64,
    pub width: i32,
    pub height: i32,
    pub duration_ms: Option<i64>,
    pub captured_at: Option<NaiveDateTime>,
    pub thumbnail: Option<Vec<u8>>,
    pub metadata: ImportMetadata,
}

#[derive(Default)]
pub struct ImportMetadata {
    pub title: Option<String>,
    pub source_url: Option<String>,
    pub is_favorite: bool,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct MediaAlbum {
    pub id: i32,
    pub name: String,
    pub is_system: bool,
    pub system_key: Option<String>,
}

#[derive(Serialize)]
pub struct MediaAssetCounts {
    pub filters: MediaAssetFilterCounts,
    pub albums: HashMap<i32, i64>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct MediaAssetFilterCounts {
    pub all: i64,
    pub favorites: i64,
    pub unassigned: i64,
    pub dance_videos: i64,
    pub body_progress: i64,
    pub artworks: i64,
}

pub enum AssetFilter {
    All,
    Favorites,
    Unassigned,
    DanceVideos,
    BodyProgress,
    Album(i32),
    Icons,
    Artworks { person_id: Option<i32> },
}
