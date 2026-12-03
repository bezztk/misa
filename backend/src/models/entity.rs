use chrono::{DateTime, Utc};
use serde::Serialize;
use serde_json::Value;

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum EntityType {
    DomainNode = 1,
    SystemTask = 2,
    Flashcard = 6,
    CalendarEntry = 7,
    Idea = 9,
    Media = 10,
    Routine = 11,
    Goal = 12,
    Person = 13,
    Track = 14,
}

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq, sqlx::Type)]
pub enum EntityRelationType {
    Contains = 1,
    DependsOn = 2,
    ShouldFollow = 3,
    RelatesTo = 4,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct EntityFieldVersion {
    pub version: i32,
    pub field_name: String,
    pub old_value: Value,
    pub new_value: Value,
    pub changed_at: DateTime<Utc>,
}
