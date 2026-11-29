use serde::{Deserialize, Serialize};
use sqlx::FromRow;

#[derive(Deserialize)]
pub struct SaveLiteraryEntry {
    pub kind: String,
    pub content: String,
    pub title: Option<String>,
    pub source: Option<String>,
    pub category_id: Option<i32>,
}

impl SaveLiteraryEntry {
    pub fn is_valid(&self) -> bool {
        !self.content.trim().is_empty()
            && match self.kind.as_str() {
                "quote" => self.title.is_none(),
                "poem" => true,
                _ => false,
            }
    }
}

#[derive(FromRow, Serialize)]
pub struct LiteraryCategory {
    pub id: i32,
    pub name: String,
}

#[derive(Deserialize)]
pub struct SaveLiteraryCategory {
    pub name: String,
}
