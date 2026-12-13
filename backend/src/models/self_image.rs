use serde::Deserialize;

use crate::models::entity::EntityType;

#[derive(Deserialize)]
#[serde(tag = "kind", rename_all = "snake_case")]
pub enum EntryFields {
    Principle {
        name: String,
        description: Option<String>,
    },
    Rule {
        statement: String,
        principle_id: Option<i32>,
    },
    Boundary {
        statement: String,
        principle_id: Option<i32>,
        initial_response: Option<String>,
        repeated_response: Option<String>,
    },
}

impl EntryFields {
    pub fn entity_type(&self) -> EntityType {
        match self {
            Self::Principle { .. } => EntityType::Principle,
            Self::Rule { .. } => EntityType::PersonalRule,
            Self::Boundary { .. } => EntityType::PersonalBoundary,
        }
    }

    pub fn primary_text(&self) -> &str {
        match self {
            Self::Principle { name, .. } => name,
            Self::Rule { statement, .. } | Self::Boundary { statement, .. } => statement,
        }
    }
}

#[derive(Deserialize)]
pub struct ArchiveUpdate {
    pub archived: bool,
}
