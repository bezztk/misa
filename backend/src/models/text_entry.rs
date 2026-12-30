use crate::models::tag::AssignedTag;
use serde::{Deserialize, Serialize};
use sqlx::FromRow;
use sqlx::types::Json;

#[derive(FromRow, Serialize)]
pub struct TextEntry {
    pub entity_id: i32,
    pub title: Option<String>,
    pub content: String,
    pub author: Option<String>,
    pub book_id: Option<i32>,
    pub book_title: Option<String>,
    pub chapter_index: Option<i32>,
    pub start_offset: Option<i32>,
    pub end_offset: Option<i32>,
    pub tags: Json<Vec<AssignedTag>>,
}

#[derive(Deserialize)]
pub struct SaveTextEntry {
    pub content: Option<String>,
    pub title: Option<String>,
    pub author: Option<String>,
}

impl SaveTextEntry {
    pub fn is_valid(&self) -> bool {
        self.content
            .as_deref()
            .is_none_or(|content| !content.trim().is_empty())
    }
}

#[derive(Deserialize)]
pub struct CreateTextEntry {
    #[serde(flatten)]
    pub entry: SaveTextEntry,
    pub book_id: Option<i32>,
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
