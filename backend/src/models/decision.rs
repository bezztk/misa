use chrono::{DateTime, NaiveDate, Utc};
use serde::Deserialize;

#[derive(Clone, Copy, Default, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum DecisionStatus {
    #[default]
    Deliberating,
    Deferred,
    Decided,
    Superseded,
    Abandoned,
}

impl DecisionStatus {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Deliberating => "deliberating",
            Self::Deferred => "deferred",
            Self::Decided => "decided",
            Self::Superseded => "superseded",
            Self::Abandoned => "abandoned",
        }
    }

    pub fn requires_recorded_decision(self) -> bool {
        matches!(self, Self::Decided | Self::Superseded)
    }
}

#[derive(Deserialize)]
pub struct DecisionTitle {
    pub title: String,
}

#[derive(Deserialize)]
pub struct DecisionStatusChange {
    pub status: DecisionStatus,
}

#[derive(Deserialize)]
pub struct DecisionDraft {
    pub title: String,
    pub question: Option<String>,
    pub situation: Option<String>,
    pub motivation: Option<String>,
    pub criteria: Option<String>,
    pub constraints: Option<String>,
    pub assumptions: Option<String>,
    pub uncertainties: Option<String>,
    pub deadline: Option<NaiveDate>,
    pub emotional_state: Option<String>,
    #[serde(default)]
    pub status: DecisionStatus,
    pub selected_alternative_id: Option<i32>,
    pub rationale: Option<String>,
    pub decisive_factors: Option<String>,
    pub accepted_drawbacks: Option<String>,
    pub remaining_doubts: Option<String>,
    pub confidence: Option<i32>,
    pub reconsideration_conditions: Option<String>,
    pub decided_at: Option<DateTime<Utc>>,
}

#[derive(Deserialize)]
pub struct DecisionAlternative {
    pub name: String,
    pub description: Option<String>,
    pub advantages: Option<String>,
    pub disadvantages: Option<String>,
    pub prerequisites: Option<String>,
    pub risks: Option<String>,
    pub opportunities: Option<String>,
    pub short_term_consequences: Option<String>,
    pub long_term_consequences: Option<String>,
    pub opportunity_costs: Option<String>,
    pub reversibility: Option<String>,
    pub personal_values: Option<String>,
}

#[derive(Deserialize)]
pub struct DecisionForecast {
    pub expected_development: String,
    pub rationale: Option<String>,
    pub probability: Option<i32>,
    pub time_horizon: Option<String>,
}

#[derive(Deserialize)]
pub struct ForecastEvaluation {
    pub actual_development: Option<String>,
    pub assessment: Option<String>,
    pub evaluated_at: Option<DateTime<Utc>>,
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum TimelineKind {
    Insight,
    PositionChange,
    Event,
    Observation,
    SelfReflection,
    UnexpectedConsequence,
    Note,
}

impl TimelineKind {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Insight => "insight",
            Self::PositionChange => "position_change",
            Self::Event => "event",
            Self::Observation => "observation",
            Self::SelfReflection => "self_reflection",
            Self::UnexpectedConsequence => "unexpected_consequence",
            Self::Note => "note",
        }
    }
}

#[derive(Deserialize)]
pub struct DecisionTimelineEntry {
    pub kind: TimelineKind,
    pub content: String,
    pub occurred_at: Option<DateTime<Utc>>,
}

#[derive(Deserialize)]
pub struct DecisionRetrospective {
    pub reviewed_at: Option<DateTime<Utc>>,
    pub actual_outcome: Option<String>,
    pub assumption_review: Option<String>,
    pub overlooked: Option<String>,
    pub unexpected_consequences: Option<String>,
    pub decision_quality: Option<String>,
    pub outcome_satisfaction: Option<String>,
    pub would_decide_again: Option<String>,
    pub lessons: Option<String>,
}
