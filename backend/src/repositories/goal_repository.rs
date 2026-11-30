use crate::models::entity::{EntityRelationType, EntityType};
use crate::models::goal::SaveGoalRequest;
use crate::repositories::{entity_relation_repository, entity_repository};
use sqlx::PgPool;

#[cfg(test)]
mod tests;

pub async fn create_goal(
    pool: &PgPool,
    context_id: i32,
    goal: &SaveGoalRequest,
) -> Result<Option<i32>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let context =
        sqlx::query_scalar::<_, i32>("SELECT id FROM contexts WHERE id = $1 FOR KEY SHARE")
            .bind(context_id)
            .fetch_optional(&mut *transaction)
            .await?;
    if context.is_none() {
        return Ok(None);
    }

    let id = entity_repository::create_entity(&mut transaction, EntityType::Goal).await?;
    sqlx::query(
        "INSERT INTO goals (entity_id, context_id, name, description, deadline)
         VALUES ($1, $2, $3, $4, $5)",
    )
    .bind(id)
    .bind(context_id)
    .bind(goal.name.trim())
    .bind(goal.description.as_deref())
    .bind(goal.deadline)
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(Some(id))
}

pub async fn update_goal(
    pool: &PgPool,
    id: i32,
    goal: &SaveGoalRequest,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "WITH updated_entity AS (
             UPDATE entities SET updated_at = NOW(), version = version + 1
             WHERE id = $1 AND type_id = $5 RETURNING id
         )
         UPDATE goals SET name = $2, description = $3, deadline = $4
         FROM updated_entity WHERE goals.entity_id = updated_entity.id",
    )
    .bind(id)
    .bind(goal.name.trim())
    .bind(goal.description.as_deref())
    .bind(goal.deadline)
    .bind(EntityType::Goal as i32)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn set_goal_completion(
    pool: &PgPool,
    id: i32,
    completed: bool,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "WITH updated_entity AS (
             UPDATE entities SET updated_at = NOW(), version = version + 1
             WHERE id = $1 AND type_id = $3 RETURNING id
         )
         UPDATE goals SET completed_at = CASE WHEN $2 THEN COALESCE(completed_at, NOW()) END
         FROM updated_entity WHERE goals.entity_id = updated_entity.id",
    )
    .bind(id)
    .bind(completed)
    .bind(EntityType::Goal as i32)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn link_entity(pool: &PgPool, goal_id: i32, entity_id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    // Lock the entities before the assignment so their deletion cannot race the insert.
    let entities = sqlx::query_scalar::<_, i32>(
        "SELECT id FROM entities WHERE id IN ($1, $2) ORDER BY id FOR KEY SHARE",
    )
    .bind(goal_id)
    .bind(entity_id)
    .fetch_all(&mut *transaction)
    .await?;
    if entities.len() != 2 {
        return Ok(false);
    }

    let assignment = sqlx::query_scalar::<_, i32>(
        "SELECT assignment.id FROM goals goal
         LEFT JOIN systemtasks task ON task.entity_id = $2
         JOIN context_entities assignment ON assignment.context_id = goal.context_id
             AND assignment.entity_id = COALESCE(task.domain_node_id, $2)
         WHERE goal.entity_id = $1
         FOR SHARE OF assignment",
    )
    .bind(goal_id)
    .bind(entity_id)
    .fetch_optional(&mut *transaction)
    .await?;
    if assignment.is_none() {
        return Ok(false);
    }

    entity_relation_repository::link(
        &mut transaction,
        goal_id,
        entity_id,
        EntityRelationType::Contains,
    )
    .await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn unlink_entity(pool: &PgPool, goal_id: i32, entity_id: i32) -> Result<(), sqlx::Error> {
    let is_goal: bool =
        sqlx::query_scalar("SELECT EXISTS (SELECT 1 FROM goals WHERE entity_id = $1)")
            .bind(goal_id)
            .fetch_one(pool)
            .await?;
    if is_goal {
        entity_relation_repository::unlink(pool, goal_id, entity_id, EntityRelationType::Contains)
            .await?;
    }
    Ok(())
}
