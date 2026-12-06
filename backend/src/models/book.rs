use serde::{Deserialize, Serialize};
use sqlx::FromRow;

#[derive(FromRow, Serialize)]
pub struct Book {
    pub id: i32,
    pub title: String,
    pub author: String,
    pub epub_file_path: String,
    pub cover_file_path: Option<String>,
    pub chapter_index: i32,
}

#[derive(Deserialize)]
pub struct CreateBook {
    pub directory_id: i64,
    pub title: String,
    pub author: String,
    pub has_cover: bool,
}

#[derive(Deserialize)]
pub struct BookProgress {
    pub chapter_index: i32,
}
