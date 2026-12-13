use serde_json::Value;
use sqlx::{PgPool, postgres::PgQueryResult};

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::experiment::{
    ExperimentEvaluation, ExperimentPlan, ExperimentUpdate, HypothesisAssessment,
};
use crate::repositories::entity_repository;

const READ_EXPERIMENTS: &str = "SELECT to_jsonb(experiment) || jsonb_build_object('display_status',
    CASE
        WHEN experiment.status <> 'open' THEN experiment.status
        WHEN calendar.today < experiment.start_date THEN 'open'
        WHEN calendar.today <= experiment.end_date THEN 'active'
        ELSE 'evaluating'
    END)
    FROM experiments experiment
    CROSS JOIN (SELECT (statement_timestamp() AT TIME ZONE 'Europe/Berlin')::date AS today) calendar
    WHERE ($1::int IS NULL OR experiment.entity_id = $1)
    ORDER BY experiment.entity_id DESC";

pub async fn list(pool: &PgPool) -> Result<Vec<Value>, sqlx::Error> {
    sqlx::query_scalar(READ_EXPERIMENTS)
        .bind(None::<i32>)
        .fetch_all(pool)
        .await
}

pub async fn details(pool: &PgPool, id: i32) -> ApiResult<Value> {
    sqlx::query_scalar(READ_EXPERIMENTS)
        .bind(id)
        .fetch_optional(pool)
        .await?
        .ok_or(ApiError::NotFound)
}

pub async fn create(pool: &PgPool, plan: ExperimentPlan) -> ApiResult<i32> {
    let mut tx = pool.begin().await?;
    let id = entity_repository::create_entity(&mut tx, EntityType::Experiment).await?;
    sqlx::query(
        "INSERT INTO experiments (entity_id, title, hypothesis, initial_situation, rules, start_date, end_date)
         VALUES ($1, $2, $3, $4, $5, $6, $7)",
    )
    .bind(id)
    .bind(plan.title.trim())
    .bind(plan.hypothesis)
    .bind(plan.initial_situation)
    .bind(plan.rules)
    .bind(plan.start_date)
    .bind(plan.end_date)
    .execute(&mut *tx)
    .await?;
    tx.commit().await?;
    Ok(id)
}

pub async fn update(pool: &PgPool, id: i32, update: ExperimentUpdate) -> ApiResult<()> {
    let ExperimentUpdate { plan, status } = update;
    let result = sqlx::query(
        "UPDATE experiments SET title = $2, hypothesis = $3, initial_situation = $4,
             rules = $5, start_date = $6, end_date = $7, status = $8
         WHERE entity_id = $1",
    )
    .bind(id)
    .bind(plan.title.trim())
    .bind(plan.hypothesis)
    .bind(plan.initial_situation)
    .bind(plan.rules)
    .bind(plan.start_date)
    .bind(plan.end_date)
    .bind(status.as_str())
    .execute(pool)
    .await?;
    ensure_updated(result)
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    entity_repository::delete_entity(pool, id, EntityType::Experiment).await
}

pub async fn evaluate(pool: &PgPool, id: i32, evaluation: ExperimentEvaluation) -> ApiResult<()> {
    let result = sqlx::query(
        "UPDATE experiments SET result = $2, hypothesis_assessment = $3 WHERE entity_id = $1",
    )
    .bind(id)
    .bind(evaluation.result)
    .bind(
        evaluation
            .hypothesis_assessment
            .as_ref()
            .map(HypothesisAssessment::as_str),
    )
    .execute(pool)
    .await?;
    ensure_updated(result)
}

fn ensure_updated(result: PgQueryResult) -> ApiResult<()> {
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    Ok(())
}
