use serde::{Deserialize, Serialize};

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

#[derive(Serialize, sqlx::FromRow)]
pub struct Product {
    pub id: i32,
    pub image_id: Option<i32>,
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub fields: ProductFields,
}

#[derive(Serialize, Deserialize, sqlx::FromRow)]
pub struct ProductFields {
    pub category_id: Option<i32>,
    pub name: String,
    pub rating: Option<i32>,
    pub rating_reason: Option<String>,
}

#[derive(Deserialize)]
pub struct SaveProductSources {
    pub source_changes: Vec<ProductSource>,
    pub removed_source_ids: Vec<i32>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct ProductSummary {
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub product: Product,
    pub lowest_price: Option<String>,
    #[sqlx(json)]
    pub sources: Vec<ProductSource>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct ProductDetails {
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub product: Product,
    #[sqlx(json)]
    pub sources: Vec<ProductSource>,
}

#[derive(Serialize, Deserialize)]
pub struct ProductSource {
    pub id: Option<i32>,
    pub name: Option<String>,
    pub url: Option<String>,
    pub price: Option<String>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct ShoppingListItem {
    pub id: i32,
    pub product_id: Option<i32>,
    pub bls_food_id: Option<i32>,
    pub name: String,
    pub quantity: Option<i32>,
    pub quantity_unit: Option<String>,
}

#[derive(Deserialize)]
pub struct SetShoppingListQuantity {
    pub quantity: Option<i32>,
    pub quantity_unit: Option<String>,
}

#[derive(Deserialize)]
pub struct AddShoppingListItem {
    pub product_id: Option<i32>,
    pub bls_food_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct SetShoppingListStatus {
    pub status: i32,
}
