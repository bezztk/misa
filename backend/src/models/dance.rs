use serde::Serialize;

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceGenre {
    pub id: i32,
    pub name: String,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct DanceCard {
    pub id: i32,
    pub name: String,
    pub thumbnail_asset_id: Option<i32>,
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
    pub name: String,
    pub tempos: Vec<DanceTempo>,
}
