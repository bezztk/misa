use chrono::{DateTime, NaiveDate, Utc};
use serde::Deserialize;

#[derive(Clone, Copy, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum DecisionStatus {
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

    pub fn can_set_manually(self, recorded: bool) -> bool {
        match self {
            Self::Deliberating | Self::Deferred => !recorded,
            Self::Decided => false,
            Self::Superseded => recorded,
            Self::Abandoned => true,
        }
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
    pub situation: Option<String>,
    pub motivation: Option<String>,
    pub criteria: Option<String>,
    pub constraints: Option<String>,
    pub uncertainties: Option<String>,
    pub deadline: Option<NaiveDate>,
    pub emotional_state: Option<String>,
    pub status: Option<DecisionStatus>,
    #[serde(flatten)]
    pub resolution: DecisionResolution,
}

#[derive(Deserialize)]
pub struct DecisionResolution {
    pub selected_alternative_id: Option<i32>,
    pub rationale: Option<String>,
    pub accepted_drawbacks: Option<String>,
    pub remaining_doubts: Option<String>,
}

#[derive(Deserialize)]
pub struct RecordDecision {
    #[serde(flatten)]
    pub resolution: DecisionResolution,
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
