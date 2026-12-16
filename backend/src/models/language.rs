use serde::{Deserialize, Serialize};
use sqlx::FromRow;

pub const WORD_EXPRESSION_TYPE_ID: i32 = 1;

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
    pub expression_type_id: i32,
    pub part_of_speech_id: Option<i32>,
    pub explanation: Option<String>,
    pub de_content: Option<String>,
    pub de_example_sentence: Option<String>,
    #[serde(default)]
    pub de_no_direct_translation: bool,
    #[serde(default = "neutral_usage_goal")]
    pub de_usage_goal_id: i32,
    #[serde(default)]
    pub de_is_favorite: bool,

    pub en_content: Option<String>,
    pub en_example_sentence: Option<String>,
    #[serde(default)]
    pub en_no_direct_translation: bool,
    #[serde(default = "neutral_usage_goal")]
    pub en_usage_goal_id: i32,
    #[serde(default)]
    pub en_is_favorite: bool,

    pub tr_content: Option<String>,
    pub tr_example_sentence: Option<String>,
    #[serde(default)]
    pub tr_no_direct_translation: bool,
    #[serde(default = "neutral_usage_goal")]
    pub tr_usage_goal_id: i32,
    #[serde(default)]
    pub tr_is_favorite: bool,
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
    pub expressions: Vec<ExpressionRow>,
    pub contexts: Vec<LanguageContext>,
    pub meanings: Vec<Meaning>,
    pub expression_types: Vec<LanguageOption>,
    pub parts_of_speech: Vec<LanguageOption>,
    pub usage_goals: Vec<LanguageOption>,
}

#[derive(FromRow, Serialize)]
pub struct ExpressionRow {
    pub id: i32,
    pub meaning_id: Option<i32>,
    pub expression_type_id: i32,
    pub part_of_speech_id: Option<i32>,
    pub has_explanation: bool,
    pub de_content: Option<String>,
    pub de_has_example_sentence: bool,
    pub de_no_direct_translation: bool,
    pub de_usage_goal_id: i32,
    pub de_is_favorite: bool,

    pub en_content: Option<String>,
    pub en_has_example_sentence: bool,
    pub en_no_direct_translation: bool,
    pub en_usage_goal_id: i32,
    pub en_is_favorite: bool,

    pub tr_content: Option<String>,
    pub tr_has_example_sentence: bool,
    pub tr_no_direct_translation: bool,
    pub tr_usage_goal_id: i32,
    pub tr_is_favorite: bool,
}

#[derive(FromRow, Serialize)]
pub struct ExpressionDetails {
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub expression: Expression,
    pub related_count: i64,
}
