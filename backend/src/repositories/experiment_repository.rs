use serde_json::Value;
use sqlx::{PgPool, postgres::PgQueryResult};

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::experiment::{
    ExperimentAction, ExperimentEvaluation, ExperimentPlan, HypothesisAssessment,
};
use crate::repositories::entity_repository;

pub async fn list(pool: &PgPool) -> Result<Vec<Value>, sqlx::Error> {
    finish_due(pool, None).await?;
    sqlx::query_scalar(
        "SELECT to_jsonb(entry) FROM (
             SELECT entity_id, title, status, planned_start_date, planned_end_date,
                    started_at, ended_at, hypothesis_assessment FROM experiments
         ) AS entry ORDER BY entry.entity_id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn details(pool: &PgPool, id: i32) -> ApiResult<Value> {
    finish_due(pool, Some(id)).await?;
    sqlx::query_scalar(
        "SELECT to_jsonb(experiment) FROM experiments experiment WHERE entity_id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await?
    .ok_or(ApiError::NotFound)
}

pub async fn create(pool: &PgPool, plan: ExperimentPlan) -> ApiResult<i32> {
    let mut tx = pool.begin().await?;
    let id = entity_repository::create_entity(&mut tx, EntityType::Experiment).await?;
    sqlx::query(
        "INSERT INTO experiments (entity_id, title, motivation, hypothesis, initial_situation,
                                  rules, observation_criteria, planned_start_date, planned_end_date)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9)",
    )
    .bind(id)
    .bind(plan.title.trim())
    .bind(plan.motivation)
    .bind(plan.hypothesis)
    .bind(plan.initial_situation)
    .bind(plan.rules)
    .bind(plan.observation_criteria)
    .bind(plan.planned_start_date)
    .bind(plan.planned_end_date)
    .execute(&mut *tx)
    .await?;
    tx.commit().await?;
    Ok(id)
}

pub async fn update(pool: &PgPool, id: i32, plan: ExperimentPlan) -> ApiResult<()> {
    finish_due(pool, Some(id)).await?;
    let result = sqlx::query(
        "UPDATE experiments SET title = $2, motivation = $3, hypothesis = $4, initial_situation = $5,
             rules = $6, observation_criteria = $7, planned_start_date = $8, planned_end_date = $9
         WHERE entity_id = $1",
    )
    .bind(id)
    .bind(plan.title.trim())
    .bind(plan.motivation)
    .bind(plan.hypothesis)
    .bind(plan.initial_situation)
    .bind(plan.rules)
    .bind(plan.observation_criteria)
    .bind(plan.planned_start_date)
    .bind(plan.planned_end_date)
    .execute(pool)
    .await?;
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    Ok(())
}

pub async fn transition(pool: &PgPool, id: i32, action: ExperimentAction) -> ApiResult<()> {
    finish_due(pool, Some(id)).await?;
    let (from, to): (&[&str], &str) = match action {
        ExperimentAction::Start => (&["planned"], "active"),
        ExperimentAction::End => (&["active"], "evaluating"),
        ExperimentAction::Cancel => (&["planned", "active"], "cancelled"),
    };
    let result = sqlx::query(
        "UPDATE experiments SET status = $3,
             started_at = CASE WHEN $3 = 'active' THEN statement_timestamp() ELSE started_at END,
             ended_at = CASE WHEN status = 'active' THEN statement_timestamp() ELSE ended_at END
         WHERE entity_id = $1 AND status = ANY($2::text[]) AND (
             status <> 'active' OR planned_end_date IS NULL
             OR planned_end_date >= (statement_timestamp() AT TIME ZONE 'Europe/Berlin')::date
         )",
    )
    .bind(id)
    .bind(from)
    .bind(to)
    .execute(pool)
    .await?;
    check_transition(pool, id, result).await
}

pub async fn evaluate(
    pool: &PgPool,
    id: i32,
    evaluation: ExperimentEvaluation,
    required_status: &str,
) -> ApiResult<()> {
    finish_due(pool, Some(id)).await?;
    let result = sqlx::query(
        "UPDATE experiments SET status = 'completed', result = $2, hypothesis_assessment = $3,
             deviations = $4, insights = $5, consequences = $6,
             evaluated_at = COALESCE(evaluated_at, statement_timestamp())
         WHERE entity_id = $1 AND status = $7",
    )
    .bind(id)
    .bind(evaluation.result)
    .bind(
        evaluation
            .hypothesis_assessment
            .as_ref()
            .map(HypothesisAssessment::as_str),
    )
    .bind(evaluation.deviations)
    .bind(evaluation.insights)
    .bind(evaluation.consequences)
    .bind(required_status)
    .execute(pool)
    .await?;
    check_transition(pool, id, result).await
}

async fn check_transition(pool: &PgPool, id: i32, result: PgQueryResult) -> ApiResult<()> {
    if result.rows_affected() > 0 {
        return Ok(());
    }
    let exists: bool =
        sqlx::query_scalar("SELECT EXISTS (SELECT 1 FROM experiments WHERE entity_id = $1)")
            .bind(id)
            .fetch_one(pool)
            .await?;
    Err(if exists {
        ApiError::Conflict
    } else {
        ApiError::NotFound
    })
}

pub async fn finish_due(pool: &PgPool, id: Option<i32>) -> Result<(), sqlx::Error> {
    sqlx::query(
        "UPDATE experiments SET status = 'evaluating',
             ended_at = GREATEST(started_at, (planned_end_date + 1)::timestamp AT TIME ZONE 'Europe/Berlin')
         WHERE status = 'active' AND ($1::int IS NULL OR entity_id = $1)
           AND planned_end_date < (statement_timestamp() AT TIME ZONE 'Europe/Berlin')::date",
    )
    .bind(id)
    .execute(pool)
    .await?;
    Ok(())
}
