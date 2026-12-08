use serde::{Deserialize, Serialize};

#[derive(Serialize, sqlx::FromRow)]
pub struct PurchaseDecision {
    pub id: i32,
    pub name: String,
    pub description: Option<String>,
    pub status: i32,
    pub product_ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct SavePurchaseDecision {
    pub name: String,
    pub description: Option<String>,
}

#[derive(Deserialize)]
pub struct FinishPurchaseDecision {
    pub status: i32,
}
