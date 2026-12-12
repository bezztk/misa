use serde::{Deserialize, Serialize};

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceGenre {
    pub id: i32,
    pub name: String,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceCard {
    pub entity_id: i32,
    pub genre_id: i32,
    pub dance_type_code: String,
    pub thumbnail_asset_id: Option<i32>,
    pub has_thumbnail: bool,
    pub has_front_video: bool,
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub fields: DanceFields,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceMasteryLevel {
    pub id: i32,
    pub name: String,
    pub description: String,
}

#[derive(Deserialize, Serialize, sqlx::FromRow)]
pub struct DanceFields {
    pub name: String,
    pub is_favorite: bool,
    pub current_level_id: Option<i32>,
    pub target_level_id: Option<i32>,
    pub notes: Option<String>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceVideo {
    pub camera: String,
    pub asset_id: i32,
    pub width: i32,
    pub height: i32,
    pub duration_ms: Option<i64>,
}

#[derive(Serialize)]
pub struct DanceTempo {
    pub bpm: i32,
    pub videos: Vec<DanceVideo>,
}

#[derive(Serialize)]
pub struct DanceDetails {
    pub entity_id: i32,
    #[serde(flatten)]
    pub fields: DanceFields,
    pub tempos: Vec<DanceTempo>,
}
