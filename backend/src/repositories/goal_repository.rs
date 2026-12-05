use crate::models::entity::{EntityRelationType, EntityType};
use crate::models::goal::SaveGoalRequest;
use crate::repositories::{context_repository, entity_relation_repository, entity_repository};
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

pub async fn set_entity_goals(
    connection: &mut PgConnection,
    entity_id: i32,
    goal_ids: &[i32],
) -> Result<bool, sqlx::Error> {
    let mut goal_ids = goal_ids.to_vec();
    goal_ids.sort_unstable();
    goal_ids.dedup();
    if !validate_goal_context(connection, entity_id, &goal_ids).await? {
        return Ok(false);
    }

    sqlx::query(
        "DELETE FROM entity_relations
         WHERE source_entity_id = $1 AND relation_type_id = $2
           AND NOT (target_entity_id = ANY($3))",
    )
    .bind(entity_id)
    .bind(EntityRelationType::ContributesTo as i32)
    .bind(&goal_ids)
    .execute(&mut *connection)
    .await?;
    sqlx::query(
        "INSERT INTO entity_relations (source_entity_id, target_entity_id, relation_type_id)
         SELECT $1, goal_id, $2 FROM unnest($3::integer[]) AS requested(goal_id)
         ON CONFLICT (source_entity_id, target_entity_id, relation_type_id) DO NOTHING",
    )
    .bind(entity_id)
    .bind(EntityRelationType::ContributesTo as i32)
    .bind(&goal_ids)
    .execute(connection)
    .await?;
    Ok(true)
}

async fn validate_goal_context(
    connection: &mut PgConnection,
    entity_id: i32,
    goal_ids: &[i32],
) -> Result<bool, sqlx::Error> {
    let Some(owner_id) = context_repository::lock_context_owner(connection, entity_id).await?
    else {
        return Ok(false);
    };
    let valid_goals = sqlx::query_scalar::<_, i32>(
        "SELECT goal.entity_id FROM goals goal
         JOIN entities goal_entity ON goal_entity.id = goal.entity_id
         JOIN context_entities assignment ON assignment.context_id = goal.context_id
         WHERE assignment.entity_id = $1 AND goal.entity_id = ANY($2) AND goal.entity_id <> $3
         ORDER BY goal.entity_id
         FOR KEY SHARE OF goal_entity FOR SHARE OF assignment",
    )
    .bind(owner_id)
    .bind(goal_ids)
    .bind(entity_id)
    .fetch_all(connection)
    .await?;
    Ok(valid_goals.len() == goal_ids.len())
}

pub async fn remove_mismatched_task_goals(
    connection: &mut PgConnection,
    node_id: i32,
    context_id: Option<i32>,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM entity_relations relation USING goals goal, systemtasks task
         WHERE relation.target_entity_id = goal.entity_id
           AND relation.source_entity_id = task.entity_id AND relation.relation_type_id = $2
           AND task.domain_node_id = $1 AND goal.context_id IS DISTINCT FROM $3",
    )
    .bind(node_id)
    .bind(EntityRelationType::ContributesTo as i32)
    .bind(context_id)
    .execute(connection)
    .await?;
    Ok(())
}

pub async fn link_entity(pool: &PgPool, goal_id: i32, entity_id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    if !validate_goal_context(&mut transaction, entity_id, &[goal_id]).await? {
        return Ok(false);
    }
    entity_relation_repository::link(
        &mut transaction,
        entity_id,
        goal_id,
        EntityRelationType::ContributesTo,
    )
    .await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn unlink_entity(pool: &PgPool, goal_id: i32, entity_id: i32) -> Result<(), sqlx::Error> {
    let mut transaction = pool.begin().await?;
    if context_repository::lock_context_owner(&mut transaction, entity_id)
        .await?
        .is_some()
    {
        entity_relation_repository::unlink(
            &mut transaction,
            entity_id,
            goal_id,
            EntityRelationType::ContributesTo,
        )
        .await?;
    }
    transaction.commit().await?;
    Ok(())
}
