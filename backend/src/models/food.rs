use serde::Serialize;
use sqlx::FromRow;

#[derive(FromRow, Serialize)]
pub struct FoodSummary {
    pub name: String,
    pub protein: Option<f64>,
    pub fat: Option<f64>,
    pub carbohydrates: Option<f64>,
}
