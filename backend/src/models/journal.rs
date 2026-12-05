use chrono::{DateTime, NaiveDate, Utc};
use serde::{Deserialize, Serialize};
use sqlx::FromRow;

#[derive(Clone, Copy, Serialize, sqlx::Type)]
#[repr(i32)]
#[serde(into = "i32")]
pub enum JournalPeriodType {
    Daily = 0,
    Weekly = 1,
    Monthly = 2,
    Yearly = 3,
}

impl From<JournalPeriodType> for i32 {
    fn from(period_type: JournalPeriodType) -> Self {
        period_type as i32
    }
}

#[derive(FromRow, Serialize)]
pub struct JournalPrompt {
    pub id: i32,
    pub period_type: JournalPeriodType,
    pub title: String,
    pub icon: Option<Vec<u8>>,
}

#[derive(Deserialize)]
pub struct JournalPromptAppearance {
    pub icon: Option<Vec<u8>>,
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
pub struct JournalMonth {
    pub prompts: Vec<JournalPrompt>,
    pub entries: Vec<JournalEntry>,
}

#[derive(Deserialize)]
pub struct JournalMonthQuery {
    pub month: NaiveDate,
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
