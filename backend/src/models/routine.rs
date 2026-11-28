use chrono::{DateTime, NaiveDate, NaiveDateTime, Utc};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};

#[derive(Deserialize)]
pub struct SaveRoutineRequest {
    pub name: Option<String>,
    pub system_routine_type_key: Option<String>,
    pub recurrence_rule: String,
    pub start_at: NaiveDateTime,
    pub end_on: Option<NaiveDate>,
    pub max_occurrences: Option<i32>,
    pub estimated_duration_minutes: i32,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct Routine {
    pub id: i32,
    pub entity_id: i32,
    pub name: String,
    pub system_routine_type_key: Option<String>,
    pub recurrence_rule: String,
    pub start_at: NaiveDateTime,
    pub end_on: Option<NaiveDate>,
    pub max_occurrences: Option<i32>,
    pub estimated_duration_minutes: i32,
    pub is_active: bool,
}

impl Routine {
    pub fn field_values(&self) -> [(i32, Value); 8] {
        [
            (1, json!(self.name)),
            (2, json!(self.recurrence_rule)),
            (3, json!(self.start_at)),
            (4, json!(self.end_on)),
            (5, json!(self.max_occurrences)),
            (6, json!(self.estimated_duration_minutes)),
            (7, json!(self.is_active)),
            (8, json!(self.system_routine_type_key)),
        ]
    }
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
