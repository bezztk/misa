use serde::{Deserialize, Serialize};
use sqlx::FromRow;
use uuid::Uuid;

#[derive(FromRow, Serialize)]
pub struct Book {
    pub id: Uuid,
    pub title: String,
    pub author: String,
    pub epub_file_path: String,
    pub cover_file_path: Option<String>,
    pub chapter_index: i32,
}

#[derive(Deserialize)]
pub struct CreateBook {
    pub id: Uuid,
    pub title: String,
    pub author: String,
    pub has_cover: bool,
}

#[derive(Deserialize)]
pub struct BookProgress {
    pub chapter_index: i32,
}
