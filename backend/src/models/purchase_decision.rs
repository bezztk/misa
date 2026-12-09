use serde::{Deserialize, Serialize};

#[derive(Serialize, sqlx::FromRow)]
pub struct PurchaseDecision {
    pub id: i32,
    pub name: String,
    pub description: Option<String>,
    pub budget: Option<String>,
    pub status: i32,
    #[sqlx(json)]
    pub candidates: Vec<PurchaseDecisionCandidate>,
}

#[derive(Serialize, Deserialize)]
pub struct PurchaseDecisionCandidate {
    pub product_id: i32,
    pub note: Option<String>,
}

#[derive(Deserialize)]
pub struct SavePurchaseDecision {
    pub name: String,
    pub description: Option<String>,
    pub budget: Option<String>,
    pub status: Option<i32>,
}

#[derive(Deserialize)]
pub struct SavePurchaseDecisionProductNote {
    pub note: Option<String>,
}

#[derive(Deserialize)]
pub struct FinishPurchaseDecision {
    pub status: i32,
}
