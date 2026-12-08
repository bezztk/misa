use crate::models::purchase_decision::PurchaseDecision;
use sqlx::PgPool;

pub async fn list(pool: &PgPool) -> Result<Vec<PurchaseDecision>, sqlx::Error> {
    sqlx::query_as(
        "SELECT decision.id, decision.name, decision.description, decision.status,
                ARRAY(SELECT product_id FROM purchase_decision_products
                      WHERE purchase_decision_id = decision.id ORDER BY product_id) AS product_ids
         FROM purchase_decisions decision
         ORDER BY decision.id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn create(
    pool: &PgPool,
    name: &str,
    description: Option<&str>,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO purchase_decisions (name, description) VALUES ($1, $2) RETURNING id",
    )
    .bind(name)
    .bind(description)
    .fetch_one(pool)
    .await
}

pub async fn update(
    pool: &PgPool,
    id: i32,
    name: &str,
    description: Option<&str>,
) -> Result<bool, sqlx::Error> {
    let result =
        sqlx::query("UPDATE purchase_decisions SET name = $2, description = $3 WHERE id = $1")
            .bind(id)
            .bind(name)
            .bind(description)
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
