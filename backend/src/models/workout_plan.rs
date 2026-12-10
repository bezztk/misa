use serde::{Deserialize, Serialize};

#[derive(Serialize, sqlx::FromRow)]
pub struct WorkoutPlan {
    pub entity_id: i32,
    pub name: String,
    pub routine_id: Option<i32>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct WorkoutPlanExercise {
    pub exercise_id: i32,
    pub name: String,
    pub image_media_asset_id: i32,
    pub position: i32,
    pub prescription: String,
    pub weight_kg: Option<f64>,
}

#[derive(Deserialize)]
pub struct WorkoutPlanFilter {
    pub exclude_exercise_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct SaveWorkoutPlanRequest {
    pub name: String,
}

#[derive(Deserialize)]
pub struct UpdateWorkoutPlanExercise {
    pub position: Option<i32>,
    pub prescription: String,
    pub weight_kg: Option<f64>,
}
