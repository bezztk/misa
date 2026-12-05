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
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub appearance: JournalPromptAppearance,
}

#[derive(Deserialize, FromRow, Serialize)]
pub struct JournalPromptAppearance {
    pub icon: Option<Vec<u8>>,
    pub background_color: Option<String>,
    pub prompt_text_color: Option<String>,
    pub entry_text_color: Option<String>,
}

impl JournalPromptAppearance {
    pub fn has_valid_colors(&self) -> bool {
        [
            self.background_color.as_deref(),
            self.prompt_text_color.as_deref(),
            self.entry_text_color.as_deref(),
        ]
        .into_iter()
        .flatten()
        .all(|color| {
            color.strip_prefix('#').is_some_and(|rgb| {
                rgb.len() == 6 && rgb.bytes().all(|byte| byte.is_ascii_hexdigit())
            })
        })
    }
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
pub struct JournalDay {
    pub prompts: Vec<JournalPrompt>,
    pub entries: Vec<JournalEntry>,
}

#[derive(Deserialize)]
pub struct JournalDateQuery {
    pub date: NaiveDate,
}

#[derive(Deserialize)]
pub struct JournalDateRangeQuery {
    pub from: NaiveDate,
    pub to: NaiveDate,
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
