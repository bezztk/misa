use chrono::{DateTime, NaiveDate, Utc};
use serde::{Deserialize, Serialize};

#[derive(Debug, Deserialize, Serialize)]
pub struct Goal {
    pub entity_id: i32,
    pub context_id: i32,
    pub name: String,
    pub description: Option<String>,
    pub deadline: Option<NaiveDate>,
    pub completed_at: Option<DateTime<Utc>>,
    pub entity_ids: Vec<i32>,
}

#[derive(Debug, Deserialize)]
pub struct SaveGoalRequest {
    pub name: String,
    pub description: Option<String>,
    pub deadline: Option<NaiveDate>,
}

#[derive(Debug, Deserialize)]
pub struct GoalCompletionRequest {
    pub completed: bool,
}
