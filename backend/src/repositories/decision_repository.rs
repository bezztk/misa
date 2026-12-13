use serde_json::Value;
use sqlx::{PgConnection, PgPool};

use crate::api::error::{ApiError, ApiResult};
use crate::models::decision::{
    DecisionAlternative, DecisionDraft, DecisionForecast, DecisionResolution, DecisionStatus,
};
use crate::models::entity::EntityType;
use crate::repositories::entity_repository;

pub async fn list(pool: &PgPool) -> Result<Vec<Value>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT to_jsonb(entry) FROM (
             SELECT entity_id, title, status, deadline, decided_at, recorded_at FROM decisions
         ) AS entry ORDER BY entry.entity_id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn details(pool: &PgPool, id: i32) -> ApiResult<Value> {
    sqlx::query_scalar(
        "SELECT to_jsonb(d) || jsonb_build_object(
             'alternatives', COALESCE((SELECT jsonb_agg(a ORDER BY a.id)
                 FROM decision_alternatives a WHERE a.decision_id = d.entity_id), '[]'::jsonb),
             'forecasts', COALESCE((SELECT jsonb_agg(to_jsonb(f) || jsonb_build_object(
                     'created_at', entity.created_at) ORDER BY f.entity_id)
                 FROM decision_forecasts f JOIN entities entity ON entity.id = f.entity_id
                 WHERE f.decision_id = d.entity_id), '[]'::jsonb)
         ) FROM decisions d WHERE d.entity_id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await?
    .ok_or(ApiError::NotFound)
}

pub async fn create(pool: &PgPool, title: &str) -> ApiResult<i32> {
    let mut tx = pool.begin().await?;
    let id = entity_repository::create_entity(&mut tx, EntityType::Decision).await?;
    sqlx::query("INSERT INTO decisions (entity_id, title) VALUES ($1, $2)")
        .bind(id)
        .bind(title)
        .execute(&mut *tx)
        .await?;
    tx.commit().await?;
    Ok(id)
}

// Serialize writes that depend on the moment the decision was recorded.
async fn lock_decision(connection: &mut PgConnection, id: i32) -> ApiResult<bool> {
    sqlx::query_scalar(
        "SELECT recorded_at IS NOT NULL FROM decisions WHERE entity_id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(connection)
    .await?
    .ok_or(ApiError::NotFound)
}

pub async fn save_draft(pool: &PgPool, id: i32, draft: DecisionDraft) -> ApiResult<()> {
    let mut tx = pool.begin().await?;
    if lock_decision(&mut tx, id).await? {
        return Err(ApiError::Conflict);
    }
    sqlx::query(
        "UPDATE decisions SET title = $2, situation = $3, motivation = $4,
             criteria = $5, constraints = $6, uncertainties = $7, deadline = $8,
             emotional_state = $9, status = COALESCE($10, status)
         WHERE entity_id = $1",
    )
    .bind(id)
    .bind(draft.title.trim())
    .bind(draft.situation)
    .bind(draft.motivation)
    .bind(draft.criteria)
    .bind(draft.constraints)
    .bind(draft.uncertainties)
    .bind(draft.deadline)
    .bind(draft.emotional_state)
    .bind(draft.status.map(DecisionStatus::as_str))
    .execute(&mut *tx)
    .await?;
    tx.commit().await?;
    Ok(())
}

pub async fn record(pool: &PgPool, id: i32, resolution: DecisionResolution) -> ApiResult<()> {
    let mut tx = pool.begin().await?;
    if lock_decision(&mut tx, id).await? {
        return Err(ApiError::Conflict);
    }
    if let Some(alternative_id) = resolution.selected_alternative_id {
        let belongs: bool = sqlx::query_scalar(
            "SELECT EXISTS (SELECT 1 FROM decision_alternatives WHERE decision_id = $1 AND id = $2)",
        )
        .bind(id)
        .bind(alternative_id)
        .fetch_one(&mut *tx)
        .await?;
        if !belongs {
            return Err(ApiError::BadRequest);
        }
    }
    sqlx::query(
        "UPDATE decisions SET status = 'decided', selected_alternative_id = $2, rationale = $3,
             accepted_drawbacks = $4, remaining_doubts = $5,
             decided_at = statement_timestamp(), recorded_at = statement_timestamp()
         WHERE entity_id = $1",
    )
    .bind(id)
    .bind(resolution.selected_alternative_id)
    .bind(resolution.rationale)
    .bind(resolution.accepted_drawbacks)
    .bind(resolution.remaining_doubts)
    .execute(&mut *tx)
    .await?;
    tx.commit().await?;
    Ok(())
}

pub async fn set_status(pool: &PgPool, id: i32, status: DecisionStatus) -> ApiResult<()> {
    let mut tx = pool.begin().await?;
    if !status.can_set_manually(lock_decision(&mut tx, id).await?) {
        return Err(ApiError::BadRequest);
    }
    sqlx::query("UPDATE decisions SET status = $2 WHERE entity_id = $1")
        .bind(id)
        .bind(status.as_str())
        .execute(&mut *tx)
        .await?;
    tx.commit().await?;
    Ok(())
}

pub async fn save_alternative(
    pool: &PgPool,
    decision_id: i32,
    id: Option<i32>,
    alternative: DecisionAlternative,
) -> ApiResult<()> {
    let mut tx = pool.begin().await?;
    if lock_decision(&mut tx, decision_id).await? {
        return Err(ApiError::Conflict);
    }
    let name = alternative.name.trim();
    let id = match id {
        Some(id) => id,
        None => sqlx::query_scalar(
            "INSERT INTO decision_alternatives (decision_id, name) VALUES ($1, $2) RETURNING id",
        )
        .bind(decision_id)
        .bind(name)
        .fetch_one(&mut *tx)
        .await?,
    };
    let result = sqlx::query(
        "UPDATE decision_alternatives SET name = $3, description = $4, advantages = $5,
             disadvantages = $6, prerequisites = $7, risks = $8, opportunities = $9,
             short_term_consequences = $10, long_term_consequences = $11, opportunity_costs = $12,
             reversibility = $13, personal_values = $14
         WHERE decision_id = $1 AND id = $2",
    )
    .bind(decision_id)
    .bind(id)
    .bind(name)
    .bind(alternative.description)
    .bind(alternative.advantages)
    .bind(alternative.disadvantages)
    .bind(alternative.prerequisites)
    .bind(alternative.risks)
    .bind(alternative.opportunities)
    .bind(alternative.short_term_consequences)
    .bind(alternative.long_term_consequences)
    .bind(alternative.opportunity_costs)
    .bind(alternative.reversibility)
    .bind(alternative.personal_values)
    .execute(&mut *tx)
    .await?;
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    tx.commit().await?;
    Ok(())
}

pub async fn delete_alternative(pool: &PgPool, decision_id: i32, id: i32) -> ApiResult<()> {
    let mut tx = pool.begin().await?;
    if lock_decision(&mut tx, decision_id).await? {
        return Err(ApiError::Conflict);
    }
    sqlx::query(
        "UPDATE decisions SET selected_alternative_id = NULL
         WHERE entity_id = $1 AND selected_alternative_id = $2",
    )
    .bind(decision_id)
    .bind(id)
    .execute(&mut *tx)
    .await?;
    let result =
        sqlx::query("DELETE FROM decision_alternatives WHERE decision_id = $1 AND id = $2")
            .bind(decision_id)
            .bind(id)
            .execute(&mut *tx)
            .await?;
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    tx.commit().await?;
    Ok(())
}

pub async fn save_forecast(
    pool: &PgPool,
    decision_id: i32,
    id: Option<i32>,
    forecast: DecisionForecast,
) -> ApiResult<()> {
    if let Some(id) = id {
        let result = sqlx::query(
            "UPDATE decision_forecasts SET expected_development = $3 WHERE decision_id = $1 AND entity_id = $2",
        )
        .bind(decision_id)
        .bind(id)
        .bind(forecast.expected_development)
        .execute(pool)
        .await?;
        if result.rows_affected() == 0 {
            return Err(ApiError::NotFound);
        }
        return Ok(());
    }

    let mut tx = pool.begin().await?;
    lock_decision(&mut tx, decision_id).await?;
    let id = entity_repository::create_entity(&mut tx, EntityType::DecisionForecast).await?;
    sqlx::query(
        "INSERT INTO decision_forecasts (entity_id, decision_id, expected_development) VALUES ($1, $2, $3)",
    )
    .bind(id)
    .bind(decision_id)
    .bind(forecast.expected_development)
    .execute(&mut *tx)
    .await?;
    tx.commit().await?;
    Ok(())
}

pub async fn delete_forecast(pool: &PgPool, decision_id: i32, id: i32) -> ApiResult<()> {
    let result = sqlx::query(
        "DELETE FROM entities USING decision_forecasts forecast
         WHERE forecast.decision_id = $1 AND forecast.entity_id = $2
           AND entities.id = forecast.entity_id AND entities.type_id = $3",
    )
    .bind(decision_id)
    .bind(id)
    .bind(EntityType::DecisionForecast as i32)
    .execute(pool)
    .await?;
    if result.rows_affected() == 0 {
        return Err(ApiError::NotFound);
    }
    Ok(())
}
