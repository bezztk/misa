use crate::models::comment::Comment;
use chrono::{DateTime, NaiveDate, NaiveDateTime, Utc};
use serde::{Deserialize, Serialize};

#[derive(Deserialize)]
pub struct CreateRoutineRequest {
    pub name: Option<String>,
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

#[derive(Debug, Clone, PartialEq, Eq, sqlx::FromRow)]
#[expect(
    dead_code,
    reason = "database entity retained for deferred routine management"
)]
pub struct SystemTaskRoutine {
    pub id: i32,
    pub systemtask_id: i32,
    pub recurrence_rule_set: String,
    pub timezone: String,
    pub is_optional: bool,
    pub is_active: bool,
}

#[derive(Debug, Clone, PartialEq, Eq, sqlx::FromRow, Serialize, Deserialize)]
pub struct SystemTaskRoutineExecutionState {
    pub id: i32,
    pub name: String,
    pub display_name: String,
}

#[derive(Debug, Clone, PartialEq, Eq, sqlx::FromRow)]
#[expect(
    dead_code,
    reason = "database entity retained for deferred execution management"
)]
pub struct SystemTaskRoutineExecution {
    pub id: i32,
    pub routine_id: i32,
    pub state_id: i32,
    pub is_optional: bool,
    pub occurrence_on: NaiveDate,
    pub scheduled_at: Option<DateTime<Utc>>,
}
