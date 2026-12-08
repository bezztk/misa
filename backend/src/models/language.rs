use serde::{Deserialize, Serialize};
use sqlx::FromRow;

#[derive(FromRow, Serialize)]
pub struct Meaning {
    pub id: i32,
    pub title: String,
    #[sqlx(json)]
    pub words: Vec<Word>,
}

#[derive(Deserialize, Serialize)]
pub struct Word {
    pub id: i32,
    pub language_code: String,
    pub term: String,
    pub example_sentence: Option<String>,
    pub explanation: Option<String>,
}

#[derive(Deserialize)]
pub struct MeaningInput {
    pub title: String,
}

#[derive(Deserialize)]
pub struct WordInput {
    pub language_code: String,
    pub term: String,
    pub example_sentence: Option<String>,
    pub explanation: Option<String>,
}
