use crate::models::goal::Goal;
use crate::models::media_asset::IconAppearance;
use serde::{Deserialize, Serialize};
use sqlx::types::Json;

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Context {
    pub id: i32,
    pub title: String,
    pub icon_id: Option<i32>,
    pub icon_color: Option<String>,
    #[sqlx(skip)]
    pub icon: Option<Vec<u8>>,
    pub entity_count: i64,
    pub goals: Json<Vec<Goal>>,
}

#[derive(Debug, Deserialize)]
pub struct SaveContextRequest {
    pub title: String,
    #[serde(flatten)]
    pub appearance: IconAppearance,
}
