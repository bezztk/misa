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

#[derive(Serialize, Deserialize)]
pub struct Product {
    pub id: i32,
    pub image_id: Option<i32>,
    #[serde(flatten)]
    pub fields: ProductFields,
}

#[derive(Serialize, Deserialize)]
pub struct ProductFields {
    pub category_id: Option<i32>,
    pub name: String,
    pub brand: Option<String>,
    pub rating: Option<i32>,
    pub rating_reason: Option<String>,
}

#[derive(Deserialize)]
pub struct SaveProductSources {
    pub source_changes: Vec<ProductSource>,
    pub removed_source_ids: Vec<i32>,
}

#[derive(Serialize, Deserialize)]
pub struct ProductSummary {
    #[serde(flatten)]
    pub product: Product,
    pub lowest_price: Option<String>,
    pub sources: Vec<ProductSource>,
}

#[derive(Serialize, Deserialize)]
pub struct ProductDetails {
    #[serde(flatten)]
    pub product: Product,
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
