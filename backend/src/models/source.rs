use serde::{Deserialize, Serialize};

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Source {
    pub id: i32,
    pub title: Option<String>,
    pub url: Option<String>,
    pub file_path: Option<String>,
    pub category_id: Option<i32>,
    pub favicon: Option<Vec<u8>>,
}

#[derive(Debug, Deserialize)]
pub struct CreateSourceRequest {
    pub url: String,
    pub title: String,
    pub category_id: Option<i32>,
}

#[derive(Debug, Deserialize)]
pub struct CreateDocumentSourceRequest {
    pub title: String,
    pub file_path: String,
    pub category_id: Option<i32>,
}

#[derive(Debug, Serialize)]
pub struct CreateSourceResponse {
    pub id: i32,
}

#[derive(Debug, Deserialize)]
pub struct UpdateSourceRequest {
    pub title: String,
    pub category_id: Option<i32>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct SourceCategory {
    pub id: i32,
    pub name: String,
}

#[derive(Debug, Deserialize)]
pub struct SaveSourceCategory {
    pub name: String,
}
