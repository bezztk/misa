use serde::{Deserialize, Serialize};
use sqlx::{FromRow, types::Json};

use super::food::FoodNutrientGroup;

#[derive(FromRow, Serialize)]
pub struct Recipe {
    pub id: i32,
    pub name: String,
    pub media_asset_id: Option<i32>,
    pub servings: i32,
}

#[derive(FromRow, Serialize)]
pub struct RecipeListEntry {
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub recipe: Recipe,
    pub kilocalories: Option<f64>,
    pub protein: Option<f64>,
    pub fat: Option<f64>,
    pub carbohydrates: Option<f64>,
}

#[derive(FromRow, Serialize)]
pub struct RecipeIngredient {
    pub id: i32,
    pub bls_food_id: i32,
    pub name: String,
    pub weight_g: f64,
}

#[derive(FromRow, Serialize)]
pub struct RecipeNutrient {
    pub code: String,
    pub name_de: String,
    pub unit: String,
    pub amount_total: Option<f64>,
    pub amount_per_serving: Option<f64>,
    pub groups: Json<Vec<FoodNutrientGroup>>,
}

#[derive(Serialize)]
pub struct RecipeDetails {
    #[serde(flatten)]
    pub recipe: Recipe,
    pub total_weight_g: f64,
    pub ingredients: Vec<RecipeIngredient>,
    pub components: Vec<RecipeNutrient>,
}

#[derive(Deserialize)]
pub struct SaveRecipe {
    pub name: String,
    pub media_asset_id: Option<i32>,
    pub servings: i32,
    pub ingredients: Vec<SaveIngredient>,
}

#[derive(Deserialize)]
pub struct SaveIngredient {
    pub bls_food_id: i32,
    pub weight_g: f64,
}
