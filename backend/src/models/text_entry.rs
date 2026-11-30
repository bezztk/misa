use chrono::{DateTime, Utc};
use serde::{Deserialize, Serialize};
use sqlx::FromRow;
use uuid::Uuid;

#[derive(FromRow, Serialize)]
pub struct TextEntry {
    pub id: i32,
    pub kind: String,
    pub category_id: Option<i32>,
    pub title: Option<String>,
    pub content: String,
    pub author: Option<String>,
    pub book_id: Option<Uuid>,
    pub book_title: Option<String>,
    pub chapter_index: Option<i32>,
    pub start_offset: Option<i32>,
    pub end_offset: Option<i32>,
    pub created_at: DateTime<Utc>,
    pub updated_at: DateTime<Utc>,
}

#[derive(Serialize)]
pub struct TextCollection {
    pub entries: Vec<TextEntry>,
    pub categories: Vec<TextCategory>,
}

#[derive(Deserialize)]
pub struct SaveTextEntry {
    pub kind: String,
    pub content: Option<String>,
    pub title: Option<String>,
    pub author: Option<String>,
    pub category_id: Option<i32>,
}

impl SaveTextEntry {
    pub fn is_valid(&self) -> bool {
        self.content
            .as_deref()
            .is_none_or(|content| !content.trim().is_empty())
            && matches!(self.kind.as_str(), "highlight" | "quote" | "poem")
    }
}

#[derive(Deserialize)]
pub struct CreateTextEntry {
    #[serde(flatten)]
    pub entry: SaveTextEntry,
    pub book_id: Option<Uuid>,
    pub chapter_index: Option<i32>,
    pub start_offset: Option<i32>,
    pub end_offset: Option<i32>,
}

impl CreateTextEntry {
    pub fn is_valid(&self) -> bool {
        self.entry.content.is_some()
            && self.entry.is_valid()
            && (self.book_id.is_none() || self.entry.author.is_none())
            && self
                .chapter_index
                .is_none_or(|chapter| self.book_id.is_some() && chapter >= 0)
            && match (self.start_offset, self.end_offset) {
                (None, None) => true,
                (Some(start), Some(end)) => {
                    self.chapter_index.is_some() && start >= 0 && end > start
                }
                _ => false,
            }
    }
}

#[derive(FromRow, Serialize)]
pub struct TextCategory {
    pub id: i32,
    pub name: String,
}

#[derive(Deserialize)]
pub struct SaveTextCategory {
    pub name: String,
}
