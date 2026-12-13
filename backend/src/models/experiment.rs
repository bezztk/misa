use chrono::NaiveDate;
use serde::Deserialize;

#[derive(Deserialize)]
pub struct ExperimentPlan {
    pub title: String,
    pub hypothesis: Option<String>,
    pub initial_situation: Option<String>,
    pub rules: Option<String>,
    pub start_date: NaiveDate,
    pub end_date: NaiveDate,
}

#[derive(Deserialize)]
pub struct ExperimentUpdate {
    #[serde(flatten)]
    pub plan: ExperimentPlan,
    pub status: ExperimentStatus,
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum ExperimentStatus {
    Open,
    Completed,
    Cancelled,
}

impl ExperimentStatus {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Open => "open",
            Self::Completed => "completed",
            Self::Cancelled => "cancelled",
        }
    }
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum HypothesisAssessment {
    Confirmed,
    PartiallyConfirmed,
    Disproved,
    Inconclusive,
}

impl HypothesisAssessment {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Confirmed => "confirmed",
            Self::PartiallyConfirmed => "partially_confirmed",
            Self::Disproved => "disproved",
            Self::Inconclusive => "inconclusive",
        }
    }
}

#[derive(Deserialize)]
pub struct ExperimentEvaluation {
    pub result: Option<String>,
    pub hypothesis_assessment: Option<HypothesisAssessment>,
}
