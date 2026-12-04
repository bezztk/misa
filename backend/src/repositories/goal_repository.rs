use crate::models::entity::{EntityRelationType, EntityType};
use crate::models::goal::SaveGoalRequest;
use crate::repositories::{entity_relation_repository, entity_repository};
use sqlx::{PgConnection, PgPool};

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

pub async fn set_entity_goal(
    connection: &mut PgConnection,
    entity_id: i32,
    context_owner_id: i32,
    goal_id: Option<i32>,
) -> Result<bool, sqlx::Error> {
    if let Some(goal_id) = goal_id {
        let valid_goal = sqlx::query_scalar::<_, i32>(
            "SELECT goal.entity_id FROM goals goal
             JOIN entities goal_entity ON goal_entity.id = goal.entity_id
             JOIN context_entities assignment ON assignment.context_id = goal.context_id
             WHERE goal.entity_id = $1 AND assignment.entity_id = $2
             FOR KEY SHARE OF goal_entity FOR SHARE OF assignment",
        )
        .bind(goal_id)
        .bind(context_owner_id)
        .fetch_optional(&mut *connection)
        .await?;
        if valid_goal.is_none() {
            return Ok(false);
        }
    }

    sqlx::query(
        "DELETE FROM entity_relations relation USING goals goal
         WHERE relation.source_entity_id = goal.entity_id
           AND relation.target_entity_id = $1 AND relation.relation_type_id = $2
           AND goal.entity_id IS DISTINCT FROM $3",
    )
    .bind(entity_id)
    .bind(EntityRelationType::Contains as i32)
    .bind(goal_id)
    .execute(&mut *connection)
    .await?;
    if let Some(goal_id) = goal_id {
        entity_relation_repository::link(
            connection,
            goal_id,
            entity_id,
            EntityRelationType::Contains,
        )
        .await?;
    }
    Ok(true)
}

pub async fn remove_mismatched_task_goals(
    connection: &mut PgConnection,
    node_id: i32,
    context_id: Option<i32>,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM entity_relations relation USING goals goal, systemtasks task
         WHERE relation.source_entity_id = goal.entity_id
           AND relation.target_entity_id = task.entity_id AND relation.relation_type_id = $2
           AND task.domain_node_id = $1 AND goal.context_id IS DISTINCT FROM $3",
    )
    .bind(node_id)
    .bind(EntityRelationType::Contains as i32)
    .bind(context_id)
    .execute(connection)
    .await?;
    Ok(())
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
