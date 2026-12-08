use crate::models::entity::EntityType;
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
    pub icon_id: Option<i32>,
    pub icon_color: Option<String>,
    #[sqlx(skip)]
    pub icon: Option<Vec<u8>>,
}

#[derive(FromRow, Serialize)]
pub struct JournalEntry {
    pub id: i32,
    pub prompt_id: Option<i32>,
    pub content: String,
    pub content_en: Option<String>,
    pub content_tr: Option<String>,
    pub date: NaiveDate,
    pub created_at: DateTime<Utc>,
    pub updated_at: DateTime<Utc>,
    #[sqlx(skip)]
    pub relations: Vec<JournalRelation>,
}

#[derive(Clone, Copy, Deserialize, Serialize, sqlx::Type)]
#[repr(i32)]
#[serde(rename_all = "snake_case")]
pub enum JournalRelationTargetKind {
    DomainNode = EntityType::DomainNode as i32,
    Task = EntityType::SystemTask as i32,
    CalendarEntry = EntityType::CalendarEntry as i32,
    Idea = EntityType::Idea as i32,
    Person = EntityType::Person as i32,
}

#[derive(FromRow, Serialize)]
pub struct JournalRelationTarget {
    pub target_id: i32,
    pub target_name: String,
    pub target_kind: JournalRelationTargetKind,
}

#[derive(FromRow, Serialize)]
pub struct JournalRelation {
    pub id: i32,
    #[serde(skip)]
    pub entry_id: i32,
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub target: JournalRelationTarget,
    pub relation_type_id: i32,
}

#[derive(Deserialize)]
pub struct CreateJournalRelation {
    pub target_id: i32,
    pub target_kind: JournalRelationTargetKind,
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

#[derive(Deserialize)]
pub enum JournalVariant {
    #[serde(rename = "en")]
    English,
    #[serde(rename = "tr")]
    Turkish,
}
