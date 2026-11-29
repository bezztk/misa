use serde::Deserialize;

#[derive(Deserialize)]
pub struct SaveLiteraryEntry {
    pub kind: String,
    pub content: String,
    pub title: Option<String>,
    pub source: Option<String>,
    pub category_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct SaveLiteraryCategory {
    pub name: String,
}
