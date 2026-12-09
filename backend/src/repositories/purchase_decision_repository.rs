use crate::models::purchase_decision::{PurchaseDecision, SavePurchaseDecision};
use sqlx::PgPool;

pub async fn list(pool: &PgPool) -> Result<Vec<PurchaseDecision>, sqlx::Error> {
    sqlx::query_as(
        "SELECT decision.id, decision.name, decision.description, decision.budget::text AS budget, decision.status,
                COALESCE((
                    SELECT jsonb_agg(jsonb_build_object('product_id', product_id, 'note', note) ORDER BY product_id)
                    FROM purchase_decision_products WHERE purchase_decision_id = decision.id
                ), '[]'::jsonb) AS candidates
         FROM purchase_decisions decision
         ORDER BY decision.id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn create(
    pool: &PgPool,
    decision: &SavePurchaseDecision,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO purchase_decisions (name, description, budget) VALUES ($1, $2, $3::text::numeric) RETURNING id",
    )
    .bind(decision.name.trim())
    .bind(&decision.description)
    .bind(&decision.budget)
    .fetch_one(pool)
    .await
}

pub async fn update(
    pool: &PgPool,
    id: i32,
    decision: &SavePurchaseDecision,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE purchase_decisions
         SET name = $2, description = $3, budget = $4::text::numeric, status = COALESCE($5, status)
         WHERE id = $1 AND ($5 IS NULL OR status IN (0, $5))",
    )
    .bind(id)
    .bind(decision.name.trim())
    .bind(&decision.description)
    .bind(&decision.budget)
    .bind(decision.status)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn finish(pool: &PgPool, id: i32, status: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE purchase_decisions SET status = $2 WHERE id = $1 AND status IN (0, $2)",
    )
    .bind(id)
    .bind(status)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM purchase_decisions WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn add_product(pool: &PgPool, id: i32, product_id: i32) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO purchase_decision_products (purchase_decision_id, product_id) VALUES ($1, $2)
         ON CONFLICT (purchase_decision_id, product_id) DO NOTHING",
    )
    .bind(id)
    .bind(product_id)
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn remove_product(pool: &PgPool, id: i32, product_id: i32) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM purchase_decision_products WHERE purchase_decision_id = $1 AND product_id = $2",
    )
    .bind(id)
    .bind(product_id)
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn set_product_note(
    pool: &PgPool,
    id: i32,
    product_id: i32,
    note: Option<&str>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE purchase_decision_products SET note = $3 WHERE purchase_decision_id = $1 AND product_id = $2",
    )
    .bind(id)
    .bind(product_id)
    .bind(note)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}
