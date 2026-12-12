use serde::{Deserialize, Serialize};
use sqlx::FromRow;
use sqlx::types::Json;

#[derive(FromRow, Serialize)]
pub struct FoodSummary {
    pub id: i32,
    pub name: String,
    pub kilocalories: Option<f64>,
    pub protein: Option<f64>,
    pub fat: Option<f64>,
    pub carbohydrates: Option<f64>,
}

#[derive(FromRow, Serialize)]
pub struct FoodIdentity {
    pub id: i32,
    pub bls_code: String,
    pub name_de: String,
    pub name_en: String,
    pub note: Option<String>,
}

#[derive(Deserialize, Serialize)]
pub struct FoodNutrientGroup {
    pub name_de: String,
    pub name_en: String,
}

#[derive(FromRow, Serialize)]
pub struct FoodComponent {
    pub code: String,
    pub name_de: String,
    pub name_en: String,
    pub unit: String,
    pub sort_order: i32,
    pub formula: Option<String>,
    pub formula_application: Option<String>,
    pub amount_per_100_g: Option<f64>,
    pub value_marker: Option<String>,
    pub provenance: Option<String>,
    pub reference: Option<String>,
    pub groups: Json<Vec<FoodNutrientGroup>>,
}

#[derive(Serialize)]
pub struct FoodDetails {
    #[serde(flatten)]
    pub food: FoodIdentity,
    pub components: Vec<FoodComponent>,
}
