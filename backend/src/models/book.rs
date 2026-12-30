use crate::models::tag::AssignedTag;
use chrono::{DateTime, Utc};
use serde::{Deserialize, Serialize};
use sqlx::FromRow;
use sqlx::types::Json;

#[derive(FromRow, Serialize)]
pub struct Book {
    pub entity_id: i32,
    pub title: String,
    pub author: String,
    pub epub_file_path: String,
    pub cover_file_path: Option<String>,
    pub description: Option<String>,
    pub language: Option<String>,
    pub publication_year: Option<i32>,
    pub word_count: Option<i32>,
    pub chapter_index: i32,
    pub progress_words: i32,
    pub is_read: bool,
    pub added_at: DateTime<Utc>,
    pub last_read_at: Option<DateTime<Utc>>,
    pub tags: Json<Vec<AssignedTag>>,
}

#[derive(Deserialize)]
pub struct CreateBook {
    pub directory_id: i64,
    #[serde(flatten)]
    pub metadata: BookMetadata,
    pub has_cover: bool,
    pub word_count: i32,
}

#[derive(Deserialize)]
pub struct BookMetadata {
    pub title: String,
    pub author: String,
    pub description: Option<String>,
    pub language: Option<String>,
    pub publication_year: Option<i32>,
}

impl BookMetadata {
    pub fn is_valid(&self) -> bool {
        !self.title.trim().is_empty()
            && self
                .publication_year
                .is_none_or(|year| (1..=9999).contains(&year))
    }
}

#[derive(Deserialize)]
#[serde(tag = "action", rename_all = "snake_case")]
pub enum BookUpdate {
    Metadata(BookMetadata),
    RegisterCover,
}

#[derive(Deserialize)]
#[serde(tag = "action", rename_all = "snake_case")]
pub enum BookProgress {
    Opened,
    Bookmark {
        chapter_index: i32,
        progress_words: i32,
        word_count: i32,
    },
    MarkRead,
}
