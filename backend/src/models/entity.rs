use chrono::{DateTime, Utc};
use serde::{Deserialize, Deserializer, Serialize};
use serde_json::Value;

#[derive(Debug, Clone, PartialEq, Eq, sqlx::FromRow, Serialize, Deserialize)]
pub struct EntityRatings {
    pub importance_id: Option<i32>,
    pub urgency_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct EntityRatingsUpdate {
    #[serde(default, deserialize_with = "present_rating")]
    pub importance_id: Option<Option<i32>>,
    #[serde(default, deserialize_with = "present_rating")]
    pub urgency_id: Option<Option<i32>>,
}

fn present_rating<'de, D: Deserializer<'de>>(
    deserializer: D,
) -> Result<Option<Option<i32>>, D::Error> {
    Option::deserialize(deserializer).map(Some)
}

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
    JournalEntry = 15,
    Product = 17,
    Dance = 18,
    FitnessExercise = 19,
    WorkoutPlan = 20,
    Decision = 21,
    DecisionForecast = 22,
    Experiment = 23,
    Principle = 24,
    PersonalRule = 25,
    PersonalBoundary = 26,
    SelfImageEntry = 27,
    CharacterTrait = 28,
}

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq, sqlx::Type)]
pub enum EntityRelationType {
    Contains = 1,
    DependsOn = 2,
    ShouldFollow = 3,
    RelatesTo = 4,
    ContributesTo = 5,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct EntityFieldVersion {
    pub version: i32,
    pub field_name: String,
    pub old_value: Value,
    pub new_value: Value,
    pub changed_at: DateTime<Utc>,
}
