use chrono::{DateTime, NaiveDate, Utc};
use serde::{Deserialize, Serialize};
use sqlx::FromRow;

#[derive(FromRow, Serialize)]
pub struct JournalPeriodType {
    pub id: i32,
    pub name: String,
}

#[derive(FromRow, Serialize)]
pub struct JournalPrompt {
    pub id: i32,
    pub period_type_id: i32,
    pub title: String,
}

#[derive(FromRow, Serialize)]
pub struct JournalEntry {
    pub id: i32,
    pub prompt_id: Option<i32>,
    pub content: String,
    pub date: NaiveDate,
    pub created_at: DateTime<Utc>,
    pub updated_at: DateTime<Utc>,
}

#[derive(Serialize)]
pub struct JournalPrompts {
    pub period_types: Vec<JournalPeriodType>,
    pub prompts: Vec<JournalPrompt>,
}

#[derive(Serialize)]
pub struct JournalDay {
    #[serde(flatten)]
    pub prompts: JournalPrompts,
    pub entries: Vec<JournalEntry>,
}

#[derive(Deserialize)]
pub struct JournalDateQuery {
    pub date: NaiveDate,
}

#[derive(Deserialize)]
pub struct CreateJournalPrompt {
    pub period_type_id: i32,
    pub title: String,
}

#[derive(Deserialize)]
pub struct UpdateJournalPrompt {
    pub title: String,
}

#[derive(Deserialize)]
pub struct CreateJournalEntry {
    pub prompt_id: Option<i32>,
    pub content: String,
    pub date: NaiveDate,
}

#[derive(Deserialize)]
pub struct UpdateJournalEntry {
    pub content: String,
}
