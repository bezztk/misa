use crate::models::tag::AssignedTag;
use serde::{Deserialize, Serialize};
use sqlx::types::Json;

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Source {
    pub id: i32,
    pub entity_id: i32,
    pub title: Option<String>,
    pub url: Option<String>,
    pub file_path: Option<String>,
    pub tags: Json<Vec<AssignedTag>>,
    pub favicon: Option<Vec<u8>>,
}

#[derive(Debug, Deserialize)]
pub struct CreateSourceRequest {
    pub url: String,
    pub title: String,
}

#[derive(Debug, Deserialize)]
pub struct CreateDocumentSourceRequest {
    pub title: String,
    pub file_path: String,
}

#[derive(Debug, Serialize)]
pub struct CreateSourceResponse {
    pub id: i32,
}

#[derive(Debug, Deserialize)]
pub struct UpdateSourceRequest {
    pub title: String,
}
