use crate::models::comment::Comment;
use chrono::{DateTime, NaiveDate, NaiveDateTime, Utc};
use serde::{Deserialize, Serialize};

#[derive(Deserialize)]
pub struct CreateRoutineRequest {
    pub name: Option<String>,
    pub is_active: Option<bool>,
    pub workout_plan_id: Option<i32>,
    pub system_routine_type_key: Option<String>,
    pub recurrence_rule: Option<String>,
    pub flexible_period: Option<String>,
    pub occurrences_per_period: Option<i32>,
    pub expiration_policy: Option<String>,
    pub start_at: NaiveDateTime,
    pub end_on: Option<NaiveDate>,
    pub max_occurrences: Option<i32>,
    pub estimated_duration_minutes: Option<i32>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct Routine {
    pub id: i32,
    pub entity_id: i32,
    pub name: String,
    pub system_routine_type_key: Option<String>,
    pub recurrence_rule: Option<String>,
    pub flexible_period: Option<String>,
    pub occurrences_per_period: Option<i32>,
    pub expiration_policy: String,
    pub start_at: NaiveDateTime,
    pub end_on: Option<NaiveDate>,
    pub max_occurrences: Option<i32>,
    pub estimated_duration_minutes: Option<i32>,
    pub is_active: bool,
    pub workout_plan_id: Option<i32>,
    #[sqlx(skip)]
    pub comments: Vec<Comment>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct RoutineListItem {
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub routine: Routine,
    pub next_scheduled_at: Option<DateTime<Utc>>,
    pub past_execution_count: i64,
}

#[derive(Deserialize)]
pub struct ScheduleRoutineExecutionRequest {
    pub scheduled_at: Option<DateTime<Utc>>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct SystemRoutineType {
    pub key: String,
    pub name: String,
    pub is_created: bool,
}
