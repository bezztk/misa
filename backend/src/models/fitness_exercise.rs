use serde::{Deserialize, Serialize};

#[derive(Deserialize, Serialize)]
pub struct LookupValue {
    pub id: i32,
    pub name: String,
}

#[derive(Deserialize, Serialize)]
pub struct FitnessExerciseCard {
    pub entity_id: i32,
    pub name: String,
    pub body_part_id: i32,
    pub equipment_id: i32,
    pub target_id: i32,
    pub secondary_muscle_ids: Vec<i32>,
    pub image_media_asset_id: i32,
}

#[derive(Deserialize, Serialize)]
pub struct FitnessCatalog {
    pub exercises: Vec<FitnessExerciseCard>,
    pub body_parts: Vec<LookupValue>,
    pub equipment: Vec<LookupValue>,
    pub muscles: Vec<LookupValue>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct FitnessExerciseDetails {
    pub entity_id: i32,
    pub name: String,
    pub muscle_group_id: i32,
    pub muscle_group_name: String,
    pub target_name: String,
    pub secondary_muscle_names: Vec<String>,
    pub gif_media_asset_id: i32,
    pub instruction_steps: Vec<String>,
    pub media_title: Option<String>,
}
