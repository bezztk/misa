use crate::models::context::{Context, SaveContextRequest};
use crate::models::entity::EntityRelationType;
use crate::models::idea::ACTIVE_IDEA_STATE_ID;
use crate::models::system_task::{IN_PROGRESS_SYSTEM_TASK_STATE_ID, OPEN_SYSTEM_TASK_STATE_ID};
use sqlx::{PgConnection, PgPool};

pub enum ContextAssignmentUpdate {
    Updated,
    NotFound,
    InvalidGoal,
}

pub async fn get_contexts(pool: &PgPool) -> Result<Vec<Context>, sqlx::Error> {
    sqlx::query_as(
        "SELECT context.id, context.title, context.icon_id, context.icon_color, icon.data AS icon,
                (SELECT COUNT(*)
                 FROM context_entities link
                 LEFT JOIN systemtasks task ON task.entity_id = link.entity_id
                 LEFT JOIN ideas idea ON idea.id = link.entity_id
                 WHERE link.context_id = context.id
                   AND (task.entity_id IS NULL OR (task.routine_execution_id IS NULL AND task.state_id IN ($2, $3)))
                   AND (idea.id IS NULL OR idea.state_id = $4)) AS entity_count,
                COALESCE((
                    SELECT jsonb_agg(to_jsonb(goal) || jsonb_build_object('entity_ids', ARRAY(
                        SELECT relation.source_entity_id
                        FROM entity_relations relation
                        WHERE relation.target_entity_id = goal.entity_id AND relation.relation_type_id = $1
                        ORDER BY relation.source_entity_id
                    )) ORDER BY goal.entity_id)
                    FROM goals goal WHERE goal.context_id = context.id
                ), '[]'::jsonb) AS goals
         FROM contexts context
         LEFT JOIN media_assets icon ON icon.id = context.icon_id AND icon.media_type = 'icon'
         ORDER BY context.title, context.id",
    )
    .bind(EntityRelationType::ContributesTo as i32)
    .bind(OPEN_SYSTEM_TASK_STATE_ID)
    .bind(IN_PROGRESS_SYSTEM_TASK_STATE_ID)
    .bind(ACTIVE_IDEA_STATE_ID)
    .fetch_all(pool)
    .await
}

pub async fn create_context(
    pool: &PgPool,
    context: &SaveContextRequest,
) -> Result<Context, sqlx::Error> {
    sqlx::query_as(
        "WITH context AS (
            INSERT INTO contexts (title, icon_id, icon_color) VALUES ($1, $2, $3)
            RETURNING id, title, icon_id, icon_color
         )
         SELECT context.id, context.title, context.icon_id, context.icon_color, icon.data AS icon,
                0::bigint AS entity_count, '[]'::jsonb AS goals
         FROM context LEFT JOIN media_assets icon ON icon.id = context.icon_id AND icon.media_type = 'icon'",
    )
    .bind(context.title.trim())
    .bind(context.appearance.icon_id)
    .bind(context.appearance.icon_color.as_deref())
    .fetch_one(pool)
    .await
}

pub async fn update_context(
    pool: &PgPool,
    id: i32,
    context: &SaveContextRequest,
) -> Result<bool, sqlx::Error> {
    let result =
        sqlx::query("UPDATE contexts SET title = $2, icon_id = $3, icon_color = $4 WHERE id = $1")
            .bind(id)
            .bind(context.title.trim())
            .bind(context.appearance.icon_id)
            .bind(context.appearance.icon_color.as_deref())
            .execute(pool)
            .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_context(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let context = sqlx::query_scalar::<_, i32>("SELECT id FROM contexts WHERE id = $1 FOR UPDATE")
        .bind(id)
        .fetch_optional(&mut *transaction)
        .await?;
    if context.is_none() {
        return Ok(false);
    }

    sqlx::query("DELETE FROM entities USING goals WHERE entities.id = goals.entity_id AND goals.context_id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    let result = sqlx::query("DELETE FROM contexts WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(result.rows_affected() > 0)
}

pub async fn lock_context_owner(
    connection: &mut PgConnection,
    entity_id: i32,
) -> Result<Option<i32>, sqlx::Error> {
    // A task attached to a node inherits its context from that node.
    sqlx::query_scalar(
        "SELECT id FROM entities
         WHERE id = COALESCE((SELECT domain_node_id FROM systemtasks WHERE entity_id = $1), $1)
         FOR NO KEY UPDATE",
    )
    .bind(entity_id)
    .fetch_optional(connection)
    .await
}

pub async fn set_entity_contexts(
    connection: &mut PgConnection,
    entity_id: i32,
    context_ids: &[i32],
) -> Result<(), sqlx::Error> {
    lock_context_owner(connection, entity_id).await?;
    if context_ids.is_empty() {
        sqlx::query("DELETE FROM context_entities WHERE entity_id = $1")
            .bind(entity_id)
            .execute(connection)
            .await?;
    } else {
        sqlx::query(
            "INSERT INTO context_entities (context_id, entity_id)
             SELECT DISTINCT context_id, $1 FROM unnest($2::integer[]) AS requested(context_id)
             ON CONFLICT (entity_id) DO UPDATE SET context_id = EXCLUDED.context_id",
        )
        .bind(entity_id)
        .bind(context_ids)
        .execute(connection)
        .await?;
    }
    Ok(())
}
