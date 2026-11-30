use crate::models::entity::EntityType;
use crate::models::goal::SaveGoalRequest;
use crate::repositories::entity_repository;
use sqlx::PgPool;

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
    sqlx::query_scalar(
        "WITH matching_assignment AS (
             SELECT assignment.id FROM context_entities assignment
             JOIN goals goal ON goal.context_id = assignment.context_id
             WHERE goal.entity_id = $1 AND assignment.entity_id = $2
             FOR KEY SHARE OF goal, assignment
         ), inserted_link AS (
             INSERT INTO context_entities (goal_id, assignment_id)
             SELECT $1, id FROM matching_assignment
             ON CONFLICT (goal_id, assignment_id) DO NOTHING
         )
         SELECT EXISTS (SELECT 1 FROM matching_assignment)",
    )
    .bind(goal_id)
    .bind(entity_id)
    .fetch_one(pool)
    .await
}

pub async fn unlink_entity(pool: &PgPool, goal_id: i32, entity_id: i32) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM context_entities link USING context_entities assignment
         WHERE link.goal_id = $1 AND assignment.entity_id = $2 AND link.assignment_id = assignment.id",
    )
    .bind(goal_id)
    .bind(entity_id)
    .execute(pool)
    .await?;
    Ok(())
}
