use chrono::{DateTime, Utc};
use serde::{Deserialize, Serialize};
use sqlx::FromRow;

fn neutral_usage_goal() -> i32 {
    1
}

#[derive(FromRow, Serialize)]
pub struct LanguageContext {
    pub id: i32,
    pub name: String,
}

#[derive(Deserialize)]
pub struct LanguageContextInput {
    pub name: String,
}

#[derive(FromRow, Serialize)]
pub struct Meaning {
    pub id: i32,
    pub context_id: i32,
    pub title: String,
}

#[derive(Deserialize)]
pub struct MeaningInput {
    pub context_id: i32,
    pub title: String,
}

#[derive(FromRow, Serialize)]
pub struct LanguageOption {
    pub id: i32,
    pub name: String,
}

#[derive(FromRow, Serialize)]
pub struct Expression {
    pub id: i32,
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub fields: ExpressionFields,
}

#[derive(FromRow, Deserialize, Serialize)]
pub struct ExpressionFields {
    pub meaning_id: Option<i32>,
    pub content: String,
    pub english_variant: Option<String>,
    #[serde(default = "neutral_usage_goal")]
    pub usage_goal_id: i32,
}

#[derive(Deserialize)]
pub struct ExpressionInput {
    pub new_meaning_title: Option<String>,
    pub new_meaning_context_id: Option<i32>,
    #[serde(flatten)]
    pub fields: ExpressionFields,
}

#[derive(Deserialize)]
pub struct ExpressionAssignment {
    pub meaning_id: Option<i32>,
}

#[derive(Serialize)]
pub struct LanguageData {
    pub expressions: Vec<Expression>,
    pub contexts: Vec<LanguageContext>,
    pub meanings: Vec<Meaning>,
    pub usage_goals: Vec<LanguageOption>,
}

#[derive(FromRow, Serialize)]
pub struct ExpressionDetails {
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub expression: Expression,
    pub related_count: i64,
}

#[derive(FromRow, Serialize)]
pub struct ExpressionReplacement {
    pub id: i32,
    pub source_expression: String,
    pub replacement_expression: String,
    pub is_done: bool,
    pub created_at: DateTime<Utc>,
}

#[derive(Deserialize)]
pub struct ExpressionReplacementInput {
    pub source_expression: String,
    pub replacement_expression: String,
}

#[derive(Deserialize)]
pub struct ExpressionReplacementStatus {
    pub is_done: bool,
}
