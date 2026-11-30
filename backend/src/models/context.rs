use crate::models::goal::Goal;
use serde::{Deserialize, Serialize};
use sqlx::types::Json;

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Context {
    pub id: i32,
    pub title: String,
    pub icon: Option<Vec<u8>>,
    pub color: Option<String>,
    pub entity_count: i64,
    pub goals: Json<Vec<Goal>>,
}

#[derive(Debug, Deserialize)]
pub struct SaveContextRequest {
    pub title: String,
    pub icon: Option<Vec<u8>>,
    pub color: Option<String>,
}
