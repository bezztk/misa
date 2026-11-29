use crate::models::literary_entry::SaveLiteraryEntry;
use chrono::{DateTime, Utc};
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

#[derive(FromRow, Serialize)]
pub struct BookAnnotation {
    pub id: i32,
    pub book_id: Uuid,
    pub chapter_index: i32,
    pub start_offset: i32,
    pub end_offset: i32,
    pub selected_text: String,
    pub created_at: DateTime<Utc>,
    pub literary_kind: Option<String>,
}

#[derive(Deserialize)]
pub struct CreateBookAnnotation {
    pub start_offset: i32,
    pub end_offset: i32,
    pub selected_text: String,
    pub literary_entry: Option<SaveLiteraryEntry>,
}
