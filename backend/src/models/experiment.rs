use chrono::NaiveDate;
use serde::Deserialize;

#[derive(Deserialize)]
pub struct ExperimentPlan {
    pub title: String,
    pub motivation: Option<String>,
    pub hypothesis: Option<String>,
    pub initial_situation: Option<String>,
    pub rules: Option<String>,
    pub observation_criteria: Option<String>,
    pub planned_start_date: Option<NaiveDate>,
    pub planned_end_date: Option<NaiveDate>,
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
    pub deviations: Option<String>,
    pub insights: Option<String>,
    pub consequences: Option<String>,
}

pub enum ExperimentAction {
    Start,
    End,
    Cancel,
}
