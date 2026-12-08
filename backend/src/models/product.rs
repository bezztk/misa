use serde::{Deserialize, Serialize};
use serde_json::Number;

#[derive(Serialize, sqlx::FromRow)]
pub struct ProductCategory {
    pub id: i32,
    pub parent_id: Option<i32>,
    pub name: String,
}

#[derive(Deserialize)]
pub struct CreateProductCategory {
    pub name: String,
    pub parent_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct SaveProductCategory {
    pub name: String,
}

#[derive(Serialize, Deserialize)]
pub struct Product {
    pub id: i32,
    #[serde(flatten)]
    pub fields: ProductFields,
}

#[derive(Serialize, Deserialize)]
pub struct ProductFields {
    pub category_id: Option<i32>,
    pub name: String,
    pub brand: Option<String>,
    pub gtin: Option<String>,
    pub image_id: Option<i32>,
    pub price: Option<Number>,
    pub rating: Option<i32>,
    pub rating_reason: Option<String>,
}

#[derive(Deserialize)]
pub struct SaveProduct {
    #[serde(flatten)]
    pub fields: ProductFields,
    pub nutrition: Option<FoodItemFields>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct ShoppingListItem {
    pub id: i32,
    pub product_id: i32,
    pub name: String,
    pub brand: Option<String>,
}

#[derive(Deserialize)]
pub struct AddShoppingListItem {
    pub product_id: i32,
}

#[derive(Deserialize)]
pub struct SetShoppingListStatus {
    pub status: i32,
}

#[derive(Serialize, Deserialize)]
pub struct FoodItem {
    pub id: i32,
    pub product_id: i32,
    #[serde(flatten)]
    pub fields: FoodItemFields,
}

#[derive(Serialize, Deserialize)]
pub struct FoodItemFields {
    pub reference_unit: ReferenceUnit,
    pub energy_kcal: Number,
    pub fat: Number,
    pub saturated_fat: Number,
    pub carbohydrates: Number,
    pub sugars: Number,
    pub protein: Number,
    pub salt: Number,
    pub fiber: Option<Number>,
}

#[derive(Clone, Copy, Serialize, Deserialize)]
pub enum ReferenceUnit {
    #[serde(rename = "100g")]
    Per100Grams,
    #[serde(rename = "100ml")]
    Per100Milliliters,
}

#[derive(Serialize)]
pub struct ProductImportPreview {
    pub gtin: String,
    pub name: Option<String>,
    pub brand: Option<String>,
    pub image_url: Option<String>,
    pub quantity: Option<String>,
    pub nutrition: Option<NutritionPreview>,
}

#[derive(Serialize)]
pub struct NutritionPreview {
    pub reference_unit: Option<ReferenceUnit>,
    pub energy_kcal: Option<Number>,
    pub fat: Option<Number>,
    pub saturated_fat: Option<Number>,
    pub carbohydrates: Option<Number>,
    pub sugars: Option<Number>,
    pub protein: Option<Number>,
    pub salt: Option<Number>,
    pub fiber: Option<Number>,
}
