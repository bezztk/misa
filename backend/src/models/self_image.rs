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
    TextEntry {
        #[serde(rename = "type")]
        entry_type: TextEntryType,
        content: String,
    },
    CharacterTrait {
        name: String,
        description: Option<String>,
        status: String,
    },
}

impl EntryFields {
    pub fn entity_type(&self) -> EntityType {
        match self {
            Self::Principle { .. } => EntityType::Principle,
            Self::Rule { .. } => EntityType::PersonalRule,
            Self::Boundary { .. } => EntityType::PersonalBoundary,
            Self::TextEntry { .. } => EntityType::SelfImageEntry,
            Self::CharacterTrait { .. } => EntityType::CharacterTrait,
        }
    }

    pub fn primary_text(&self) -> &str {
        match self {
            Self::Principle { name, .. } | Self::CharacterTrait { name, .. } => name,
            Self::Rule { statement, .. } | Self::Boundary { statement, .. } => statement,
            Self::TextEntry { content, .. } => content,
        }
    }
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum TextEntryType {
    Strength,
    Weakness,
    LifeGoal,
}

impl TextEntryType {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Strength => "strength",
            Self::Weakness => "weakness",
            Self::LifeGoal => "life_goal",
        }
    }
}

#[derive(Deserialize)]
pub struct TraitStatusUpdate {
    pub status: String,
}

#[derive(Deserialize)]
pub struct ArchiveUpdate {
    pub archived: bool,
}
